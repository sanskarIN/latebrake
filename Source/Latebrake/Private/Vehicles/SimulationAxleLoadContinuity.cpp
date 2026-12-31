#include "Vehicles/SimulationAxleLoadContinuity.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
constexpr double FullSupportConfirmationSeconds = 0.06;
constexpr double RearRestrictionHoldSeconds = 0.18;
constexpr double RearRestrictionReleasePerSecond = 2.5;
constexpr double TimeEpsilon = 1.0e-9;
constexpr double MaxQuietVerticalCmPerSecond = 115.0;
constexpr double VelocityDiscontinuityNoiseCmPerSecond = 8.0;
constexpr double MaxQuietPlanarDeltaVPerSecond = 3500.0;
constexpr double ProbeDepthNoiseCm = 6.0;
constexpr double ProbeDepthChangeRateCmPerSecond = 250.0;

bool IsCurrentRearSupported(const ChassisGroundContactSample& ground) noexcept
{
    // The whole contact validator has already checked finite ranges.
    // FL, FR, RL, RR. Only current explicitly accepted support may convey
    // an envelope to the same-frame rear drive/engine-brake limit.
    for (unsigned i = 2; i < ground.Probes.size(); ++i)
    {
        const auto& p = ground.Probes[i];
        if (p.Hit && p.DistanceCm <= ChassisContactMaximumSupportedHeightCm &&
            p.GroundNormalZ >= ChassisContactMinimumGroundNormalZ)
            return true;
    }
    return false;
}
} // namespace

void SimulationAxleLoadContinuity::BreakSamplePair() noexcept
{
    MeasuredTransfer.Suspend();
    HasFullEndpoint = false;
    LastFull = {};
    FullSupportSeconds = 0.0;
}

void SimulationAxleLoadContinuity::Suspend() noexcept
{
    BreakSamplePair();
    HasEpoch = false;
    Epoch = 0;
    PublishedLastFrame = false;
    HasShadow = false;
    LastAppliedRearFraction = 1.0;
    ShadowRearFraction = 1.0;
    IncompleteSeconds = 0.0;
}

bool SimulationAxleLoadContinuity::Consecutive(const Evidence& a,
    const Evidence& b, double dt) noexcept
{
    if (a.ForwardX * b.ForwardX + a.ForwardY * b.ForwardY < TransferMinHeadingCosine ||
        std::hypot(b.VelocityX - a.VelocityX, b.VelocityY - a.VelocityY) >
            VelocityDiscontinuityNoiseCmPerSecond + MaxQuietPlanarDeltaVPerSecond * dt)
        return false;

    // A sudden floor-ray depth jump may be a discontinuity even when one
    // planar velocity column appears smooth. This is a validity envelope,
    // not measured spring compression or a new suspension forces model.
    const double depthLimit = ProbeDepthNoiseCm + dt *
        (ProbeDepthChangeRateCmPerSecond + std::max(std::abs(a.VerticalSpeed),
                                                   std::abs(b.VerticalSpeed)));
    for (unsigned i = 0; i < a.ProbeDepths.size(); ++i)
    {
        if (std::abs(a.ProbeDepths[i] - b.ProbeDepths[i]) > depthLimit)
            return false;
    }
    return true;
}

double SimulationAxleLoadContinuity::AdvanceRearCeiling(
    bool fresh, double target, double dt) noexcept
{
    if (fresh)
    {
        // A new more restrictive estimate always applies immediately.
        // Only a post-gap upward recovery can be rate limited.
        if (HasShadow)
        {
            ShadowRearFraction = std::min(target, ShadowRearFraction +
                RearRestrictionReleasePerSecond * dt);
            HasShadow = ShadowRearFraction + TimeEpsilon < target;
        }
        LastAppliedRearFraction = HasShadow ? ShadowRearFraction : target;
        IncompleteSeconds = 0.0;
        PublishedLastFrame = true;
        return LastAppliedRearFraction;
    }

    if (PublishedLastFrame)
    {
        ShadowRearFraction = LastAppliedRearFraction;
        HasShadow = ShadowRearFraction + TimeEpsilon < 1.0;
        IncompleteSeconds = 0.0;
        PublishedLastFrame = false;
    }
    if (!HasShadow)
        return 1.0;

    const double before = IncompleteSeconds;
    IncompleteSeconds = std::min(1.0, IncompleteSeconds + dt);
    // Count only the portion of a frame after the brief dropout hold.
    // One gap partition cannot release more torque than another that
    // observed exactly the same elapsed eligible interval.
    const double releaseInterval = std::max(0.0, IncompleteSeconds - RearRestrictionHoldSeconds) -
        std::max(0.0, before - RearRestrictionHoldSeconds);
    ShadowRearFraction = std::min(1.0, ShadowRearFraction +
        RearRestrictionReleasePerSecond * releaseInterval);
    HasShadow = ShadowRearFraction + TimeEpsilon < 1.0;
    return HasShadow ? ShadowRearFraction : 1.0;
}

SimulationAxleLoadFrame SimulationAxleLoadContinuity::Advance(
    const SimulationAxleLoadSample& s) noexcept
{
    const auto ground = EvaluateChassisGroundContact(s.Ground);
    const double heading = std::hypot(s.ForwardX, s.ForwardY);
    const double speed = std::hypot(s.VelocityX, s.VelocityY);
    if (!ground.Valid || s.Ground.DeltaSeconds < TransferMinFrameSeconds ||
        !std::isfinite(heading) || heading < .95 || heading > 1.001 ||
        !std::isfinite(speed) || speed > TransferMaxSpeedCmPerSecond)
    {
        // Corrupt/too-long observations are not an observed short gap.
        // Release no stale quantitative authority from malformed inputs.
        Suspend();
        return {};
    }
    if (!HasEpoch || Epoch != s.PlacementEpoch)
    {
        Suspend();
        HasEpoch = true;
        Epoch = s.PlacementEpoch;
    }

    SimulationAxleLoadFrame out;
    out.Valid = true;
    const double dt = s.Ground.DeltaSeconds;
    const bool rearSupported = ground.HasDriveContact && IsCurrentRearSupported(s.Ground);
    const double supportedCeiling = rearSupported ? ground.ContactTractionScale : 0.0;
    if (!rearSupported || ground.SupportingProbes != 4 ||
        std::abs(s.Ground.ChassisVerticalSpeedCmPerSecond) > MaxQuietVerticalCmPerSecond)
    {
        BreakSamplePair();
        out.Phase = rearSupported ? SimulationAxleLoadPhase::PartialContact
                                  : SimulationAxleLoadPhase::UnsupportedRear;
        out.ConservativeRearFraction = AdvanceRearCeiling(false, 1.0, dt);
        out.Transfer.RearDriveScale = supportedCeiling * out.ConservativeRearFraction;
        return out;
    }

    Evidence endpoint{s.VelocityX, s.VelocityY, s.ForwardX / heading, s.ForwardY / heading,
        s.Ground.ChassisVerticalSpeedCmPerSecond, {}};
    for (unsigned i = 0; i < s.Ground.Probes.size(); ++i)
        endpoint.ProbeDepths[i] = s.Ground.Probes[i].DistanceCm;

    const bool coherent = HasFullEndpoint && Consecutive(LastFull, endpoint, dt);
    const bool qualifiedAtStart = FullSupportSeconds + TimeEpsilon >=
        FullSupportConfirmationSeconds;
    if (!coherent)
        BreakSamplePair();

    const auto estimate = MeasuredTransfer.Observe({dt, s.VelocityX, s.VelocityY,
        endpoint.ForwardX, endpoint.ForwardY, ground});
    LastFull = endpoint;
    HasFullEndpoint = true;
    const bool admittedPair = coherent && estimate.HasEstimate;
    FullSupportSeconds = admittedPair
        ? std::min(FullSupportConfirmationSeconds, FullSupportSeconds + dt)
        : 0.0;
    out.FullSupportSeconds = FullSupportSeconds;
    if (!admittedPair || !qualifiedAtStart)
    {
        out.Phase = SimulationAxleLoadPhase::Reacquiring;
        out.ConservativeRearFraction = AdvanceRearCeiling(false, 1.0, dt);
        out.Transfer.RearDriveScale = supportedCeiling * out.ConservativeRearFraction;
        return out;
    }

    out.Phase = SimulationAxleLoadPhase::Tracking;
    out.Transfer = estimate;
    out.ConservativeRearFraction = AdvanceRearCeiling(true,
        std::clamp(estimate.RearDriveScale / supportedCeiling, 0.0, 1.0), dt);
    out.Transfer.RearDriveScale = supportedCeiling * out.ConservativeRearFraction;
    return out;
}
} // namespace latebrake
