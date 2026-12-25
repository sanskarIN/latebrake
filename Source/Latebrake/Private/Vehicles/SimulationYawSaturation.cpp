#include "Vehicles/SimulationYawSaturation.h"

#include "Vehicles/LateralGripBudget.h"
#include "Vehicles/SpeedAwareYawTorque.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace latebrake
{
namespace
{
constexpr double MinObservedTravelCmPerSecond = 550.0;
constexpr double MinimumExistingYawRate = .04;
constexpr double MinimumSteeringRequest = .015;
constexpr double MaximumAppliedTrim = .55;
constexpr double TrimAttackSeconds = .075;
constexpr double TrimReleaseSeconds = .16;
constexpr double MinimumCredibleAvailability = 15.0;
constexpr double SlipTrimStart = .25;
constexpr double SlipTrimFull = .65;
constexpr double UtilizationTrimStart = .78;
constexpr double UtilizationTrimFull = .98;
constexpr double FallingSlipRateStart = .50;
constexpr double FallingSlipRateFull = 2.00;

bool FiniteRange(double v, double minimum, double maximum) noexcept
{
    return std::isfinite(v) && minimum <= v && v <= maximum;
}

double SmoothRange(double value, double begin, double end) noexcept
{
    const double unit = std::clamp((value - begin) / (end - begin), 0.0, 1.0);
    return unit * unit * (3.0 - 2.0 * unit);
}

bool FrontAndRear(unsigned mask) noexcept
{
    return (mask & 0x3u) != 0u && (mask & 0xCu) != 0u;
}

unsigned ContactMask(const ChassisGroundContactSample& admitted) noexcept
{
    unsigned mask = 0;
    for (unsigned i = 0; i < admitted.Probes.size(); ++i)
    {
        const auto& p = admitted.Probes[i];
        if (p.Hit && p.DistanceCm <= ChassisContactMaximumSupportedHeightCm &&
            p.GroundNormalZ >= ChassisContactMinimumGroundNormalZ)
            mask |= 1u << i;
    }
    return mask;
}

struct ExposureStep final
{
    double End = 0.0;
    double Mean = 0.0;
};

ExposureStep AdvanceExposure(double previous, double target, double dt) noexcept
{
    const double seconds = target > previous ? TrimAttackSeconds : TrimReleaseSeconds;
    const double x = dt / seconds;
    const double step = -std::expm1(-x);
    const double average = x < 1.0e-4
        ? x * (.5 - x * (1.0 / 6.0 - x / 24.0))
        : 1.0 - step / x;
    const double lo = std::min(previous, target);
    const double hi = std::max(previous, target);
    return {std::clamp(previous + (target - previous) * step, lo, hi),
        std::clamp(previous + (target - previous) * average, lo, hi)};
}
} // namespace

void SimulationYawSaturation::Suspend() noexcept
{
    HasEndpoint = false;
    Epoch = 0;
    SupportMask = 0;
    TravelDirection = 0;
    YawDirection = 0;
    SlipSide = 0;
    PriorSlipRatio = 0.0;
    PriorYaw = 0.0;
    TrimEvidence = 0.0;
}

SimulationYawSaturationFrame SimulationYawSaturation::Advance(
    const SimulationYawSaturationSample& s) noexcept
{
    SimulationYawSaturationFrame out;
    const auto ground = EvaluateChassisGroundContact(s.Contact);
    const double speed = std::hypot(s.LongitudinalCmPerSecond, s.LateralCmPerSecond);
    if (!ground.Valid ||
        !FiniteRange(speed, 0.0, 15000.01) ||
        !FiniteRange(s.MassKg, 100.0, 15000.0) ||
        !FiniteRange(s.YawRadiansPerSecond, -12.0, 12.0) ||
        !FiniteRange(s.TargetYawRadiansPerSecond, -1.05, 1.05) ||
        !FiniteRange(s.ExistingYawTorque, -SteeringTorqueLimitPerMass * s.MassKg,
            SteeringTorqueLimitPerMass * s.MassKg) ||
        !FiniteRange(s.LateralAvailabilityCmPerSecondSquared, 0.0,
            4.0 * SimulationLateralAccelerationBudget) ||
        !std::isfinite(s.PlannedRightForce) ||
        s.PlannedRightForce * s.LateralCmPerSecond > 1.0)
    {
        // This supplemental observer cannot clear chassis velocity or
        // override the original primary actuator's validity checks.
        Suspend();
        return out;
    }

    const double applied = std::abs(s.PlannedRightForce) / s.MassKg;
    const double availability = s.LateralAvailabilityCmPerSecondSquared;
    if (applied > availability + 1.0e-7 * std::max(1.0, availability))
    {
        Suspend();
        return out;
    }
    out.EvidenceValid = true;
    const auto support = ContactMask(s.Contact);
    const bool supported = ground.HasDriveContact && ground.SupportingProbes >= 3 &&
        FrontAndRear(support) && s.FrontAuthorityAdmitted;
    const bool energizingRequestedYaw =
        std::abs(s.YawRadiansPerSecond) >= MinimumExistingYawRate &&
        std::abs(s.TargetYawRadiansPerSecond) >= MinimumSteeringRequest &&
        s.ExistingYawTorque * s.YawRadiansPerSecond > 0.0 &&
        s.TargetYawRadiansPerSecond * s.YawRadiansPerSecond > 0.0;
    if (s.BrakePriority || !supported || !energizingRequestedYaw ||
        std::abs(s.LongitudinalCmPerSecond) < MinObservedTravelCmPerSecond)
    {
        // Driver recovery torque, zero-angle damping, and priority braking
        // bypass the trim outright. Never preserve a stale restriction in
        // a new direction or an airborne/pause state.
        Suspend();
        out.Phase = SimulationYawSaturationPhase::Bypassed;
        return out;
    }

    const double dt = s.Contact.DeltaSeconds;
    const double slip = std::abs(s.LateralCmPerSecond) /
        std::max(MinObservedTravelCmPerSecond, std::abs(s.LongitudinalCmPerSecond));
    const double utilization = availability >= MinimumCredibleAvailability
        ? std::min(1.0, applied / availability) : 0.0;
    out.SlipRatio = slip;
    out.LateralUtilization = utilization;
    const int travel = s.LongitudinalCmPerSecond < 0.0 ? -1 : 1;
    const int yaw = s.YawRadiansPerSecond < 0.0 ? -1 : 1;
    const int slipSide = s.LateralCmPerSecond < 0.0 ? -1 :
        s.LateralCmPerSecond > 0.0 ? 1 : 0;
    const bool coherent = HasEndpoint && Epoch == s.ContactEpoch &&
        travel == TravelDirection && yaw == YawDirection && slipSide == SlipSide &&
        FrontAndRear(SupportMask & support) &&
        std::abs(s.YawRadiansPerSecond - PriorYaw) <= .24 + 12.0 * dt;
    const double slipDecreasePerSecond = coherent
        ? (PriorSlipRatio - slip) / dt : 0.0;
    HasEndpoint = true;
    Epoch = s.ContactEpoch;
    SupportMask = support;
    TravelDirection = travel;
    YawDirection = yaw;
    SlipSide = slipSide;
    PriorSlipRatio = slip;
    PriorYaw = s.YawRadiansPerSecond;
    if (!coherent)
    {
        TrimEvidence = 0.0;
        out.Phase = SimulationYawSaturationPhase::Observing;
        return out;
    }

    // Actual lateral use (not raw demand alone) plus measurable sideslip
    // are both necessary. Easing the trim as slip recovers avoids repeated
    // steering cut/rejoin during a catch, without adding a new yaw command.
    const double recovering = SmoothRange(slipDecreasePerSecond,
        FallingSlipRateStart, FallingSlipRateFull);
    const double target = s.LateralRequestGripLimited
        ? SmoothRange(slip, SlipTrimStart, SlipTrimFull) *
            SmoothRange(utilization, UtilizationTrimStart, UtilizationTrimFull) *
            (1.0 - recovering)
        : 0.0;
    const bool releasing = target < TrimEvidence;
    const auto shaped = AdvanceExposure(TrimEvidence, target, dt);
    TrimEvidence = shaped.End;
    out.EndTrimEvidence = shaped.End;
    out.YawDriveScale = 1.0 - MaximumAppliedTrim * shaped.Mean;
    out.Phase = shaped.End <= 1.0e-10 ? SimulationYawSaturationPhase::Observing :
        releasing ? SimulationYawSaturationPhase::Releasing : SimulationYawSaturationPhase::Trimming;
    return out;
}
} // namespace latebrake
