#include "Vehicles/SimulationLaunchAdmission.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace latebrake
{
namespace
{
constexpr double LaunchSupportSeconds = 0.09;
constexpr double TimingEpsilon = 1.0e-9;
constexpr double MaxPlanarCmPerSecond = 15000.0;
constexpr double MaxObservedYawRadiansPerSecond = 40.0;
constexpr double MaxQuietVerticalCmPerSecond = 90.0;
constexpr double MaxQuietYawRadiansPerSecond = 0.9;
constexpr double ParkedLimitCmPerSecond = 120.0;
constexpr double ParkedSidewaysFloor = 90.0;
constexpr double RollingSidewaysFraction = 0.22;
constexpr double MinObservableForce = 1.0;
constexpr double MaxReasonableForce = 1.0e8;

unsigned SupportIdentity(const ChassisGroundContactSample& raw) noexcept
{
    // This does not make springs or load measurements. Preserve the exact
    // identities of the four real, already validated floor cast results.
    unsigned mask = 0;
    for (unsigned index = 0; index < raw.Probes.size(); ++index)
    {
        const auto& probe = raw.Probes[index];
        if (probe.Hit && probe.DistanceCm <= ChassisContactMaximumSupportedHeightCm &&
            probe.GroundNormalZ >= ChassisContactMinimumGroundNormalZ)
            mask |= 1u << index;
    }
    return mask;
}

bool HasStableLaunchSupport(unsigned mask) noexcept
{
    // FL, FR, RL, RR. Both driven rear contacts and at least one forward
    // contact are necessary for a freshly placed, unsettled live chassis.
    return (mask & 0xCu) == 0xCu && (mask & 0x3u) != 0;
}

bool IsCoherentMotion(const SimulationLaunchSample& s,
    double priorForward, double priorSideways, double priorYaw) noexcept
{
    const double dt = s.Contact.DeltaSeconds;
    // These are conservative discontinuity checks, not force/acceleration
    // estimates. A new collision or teleport cannot donate elapsed time.
    return std::abs(s.ForwardCmPerSecond - priorForward) <= 55.0 + 3000.0 * dt &&
        std::abs(s.SidewaysCmPerSecond - priorSideways) <= 55.0 + 3000.0 * dt &&
        std::abs(s.YawRadiansPerSecond - priorYaw) <= 0.18 + 7.0 * dt;
}
} // namespace

void SimulationLaunchAdmission::Suspend() noexcept
{
    ArmedPermit = 0;
    PriorSupport = 0;
    PriorForward = 0.0;
    PriorSideways = 0.0;
    PriorYaw = 0.0;
    SettledSeconds = 0.0;
}

void SimulationLaunchAdmission::Reset() noexcept
{
    Suspend();
    ObservedPlacement = false;
    HasLaunched = false;
    Placement = 0;
    // Permit generation is never rewound: delayed receipts from a previous
    // race or placement cannot accidentally match a newly admitted frame.
}

SimulationLaunchFrame SimulationLaunchAdmission::Advance(
    const SimulationLaunchSample& s) noexcept
{
    ArmedPermit = 0;
    SimulationLaunchFrame out;
    if (!ObservedPlacement || Placement != s.PlacementEpoch)
    {
        Suspend();
        ObservedPlacement = true;
        Placement = s.PlacementEpoch;
        HasLaunched = false;
    }
    if (!s.LiveRaceAuthorized)
    {
        Suspend();
        return out;
    }
    if (HasLaunched)
    {
        // Ordinary stops/wheel lift later in a race still belong to the
        // existing chassis and drivetrain controls. No second launch gate.
        out.Phase = SimulationLaunchPhase::Launched;
        out.AllowsPropulsion = true;
        return out;
    }

    const auto ground = EvaluateChassisGroundContact(s.Contact);
    const double speed = std::hypot(s.ForwardCmPerSecond, s.SidewaysCmPerSecond);
    if (!ground.Valid || !std::isfinite(speed) || speed > MaxPlanarCmPerSecond ||
        !std::isfinite(s.YawRadiansPerSecond) ||
        std::abs(s.YawRadiansPerSecond) > MaxObservedYawRadiansPerSecond)
    {
        Suspend();
        return out;
    }

    out.Phase = SimulationLaunchPhase::AwaitingSupport;
    const unsigned support = SupportIdentity(s.Contact);
    const bool quiet = ground.HasDriveContact && HasStableLaunchSupport(support) &&
        std::abs(s.Contact.ChassisVerticalSpeedCmPerSecond) <= MaxQuietVerticalCmPerSecond &&
        std::abs(s.YawRadiansPerSecond) <= MaxQuietYawRadiansPerSecond &&
        std::abs(s.SidewaysCmPerSecond) <= std::max(ParkedSidewaysFloor,
            RollingSidewaysFraction * std::abs(s.ForwardCmPerSecond));
    if (!quiet)
    {
        Suspend();
        return out;
    }

    const bool interval = HasStableLaunchSupport(support & PriorSupport) &&
        IsCoherentMotion(s, PriorForward, PriorSideways, PriorYaw);
    const bool qualifiedAtStart = SettledSeconds + TimingEpsilon >= LaunchSupportSeconds;
    PriorSupport = support;
    PriorForward = s.ForwardCmPerSecond;
    PriorSideways = s.SidewaysCmPerSecond;
    PriorYaw = s.YawRadiansPerSecond;
    SettledSeconds = interval
        ? std::min(LaunchSupportSeconds, SettledSeconds + s.Contact.DeltaSeconds)
        : 0.0;
    out.CoherentSeconds = SettledSeconds;
    if (!interval || !qualifiedAtStart)
    {
        // Gate the entirety of the completing interval: seeing an endpoint
        // cannot grant propulsion for an interval that just finished.
        out.Phase = SimulationLaunchPhase::Settling;
        return out;
    }

    out.Phase = speed <= ParkedLimitCmPerSecond
        ? SimulationLaunchPhase::ReadyParked : SimulationLaunchPhase::ReadyRolling;
    if (s.WantsUnblockedDrive && NextPermit < std::numeric_limits<std::uint64_t>::max())
    {
        ArmedPermit = ++NextPermit;
        out.LaunchPermit = ArmedPermit;
        out.AllowsPropulsion = true;
    }
    return out;
}

bool SimulationLaunchAdmission::RecordMotorSubmission(
    std::uint64_t permit, double signedForce) noexcept
{
    if (permit == 0 || permit != ArmedPermit || HasLaunched)
        return false;
    ArmedPermit = 0;
    if (!std::isfinite(signedForce) || std::abs(signedForce) < MinObservableForce ||
        std::abs(signedForce) > MaxReasonableForce)
        return false; // neutral or rejected submission is not a launch
    HasLaunched = true;
    return true;
}
} // namespace latebrake
