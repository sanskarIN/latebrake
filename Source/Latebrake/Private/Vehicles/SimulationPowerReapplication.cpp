#include "Vehicles/SimulationPowerReapplication.h"

#include "Vehicles/SimulationDriveDelivery.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
constexpr double RecoveringCapacityRisePerSecond = 2500.0; // cm/s³
constexpr double MinRollingSpeedCmPerSecond = 750.0;
constexpr double MaxRollingVerticalCmPerSecond = 105.0;
constexpr double SpeedJumpNoiseCmPerSecond = 60.0;
constexpr double MaxRollingSpeedChangePerSecond = 3800.0;
constexpr double CapacityFractionEpsilon = 1.0e-8;
constexpr double MaxCapForce = 1.0e8;

bool FiniteRange(double value, double minimum, double maximum) noexcept
{
    return std::isfinite(value) && minimum <= value && value <= maximum;
}

bool Near(double a, double b) noexcept
{
    return std::abs(a - b) <= CapacityFractionEpsilon *
        std::max({1.0, std::abs(a), std::abs(b)});
}

bool ConsistentCap(const SimulationPowerReapplicationSample& s) noexcept
{
    const auto& cap = s.CurrentCap;
    if (!cap.Valid || !FiniteRange(s.RequestedForwardForce, -MaxCapForce, MaxCapForce) ||
        !FiniteRange(cap.ForceScale, 0.0, 1.0) ||
        !FiniteRange(cap.AvailableForwardForce, 0.0, MaxCapForce) ||
        !std::isfinite(cap.ForwardForce))
        return false;

    const double request = std::abs(s.RequestedForwardForce);
    const double expectedScale = request > 0.
        ? std::min(1.0, cap.AvailableForwardForce / request) : 1.0;
    return Near(expectedScale, cap.ForceScale) &&
        Near(cap.ForwardForce, s.RequestedForwardForce * expectedScale) &&
        cap.GripLimited == (request > cap.AvailableForwardForce + 1.0e-7);
}

unsigned MeasuredRearMask(const ChassisGroundContactSample& valid) noexcept
{
    unsigned mask = 0;
    for (unsigned i = 2; i < valid.Probes.size(); ++i)
    {
        const auto& p = valid.Probes[i];
        if (p.Hit && p.DistanceCm <= ChassisContactMaximumSupportedHeightCm &&
            p.GroundNormalZ >= ChassisContactMinimumGroundNormalZ)
            mask |= 1u << i;
    }
    return mask;
}

struct Rise final
{
    double End = 0.0;
    double Mean = 0.0;
};

Rise AheadBy(double previous, double observedCap, double dt) noexcept
{
    // Falling grip/contact is applied immediately. Only restoration of
    // already limited available acceleration may rise more gradually.
    const double start = std::min(previous, observedCap);
    const double risingTime = std::min(dt,
        (observedCap - start) / RecoveringCapacityRisePerSecond);
    const double end = std::min(observedCap,
        start + risingTime * RecoveringCapacityRisePerSecond);
    const double mean = (risingTime * (start + end) * .5 + (dt - risingTime) * end) / dt;
    return {end, std::clamp(mean, start, end)};
}
} // namespace

void SimulationPowerReapplication::Suspend() noexcept
{
    HasEpisode = false;
    RestrictedEpisode = false;
    Epoch = 0;
    RearMask = 0;
    Gear = 0;
    DriveDirection = 0;
    LastMeasuredSpeed = 0.0;
    EndAllowance = 0.0;
}

SimulationPowerReapplicationFrame SimulationPowerReapplication::Advance(
    const SimulationPowerReapplicationSample& s) noexcept
{
    SimulationPowerReapplicationFrame out;
    if (!ConsistentCap(s) || !FiniteRange(s.MassKg, 100.0, 15000.0))
    {
        Suspend();
        return out;
    }

    const auto ground = EvaluateChassisGroundContact(s.Contact);
    const auto rear = EvaluateDrivenChassisContact(s.Contact);
    if (!ground.Valid || !rear.Valid ||
        s.CurrentCap.AvailableForwardForce > s.MassKg * 4.0 *
            SimulationCombinedGripBudget * rear.Limit + 1.0e-7)
    {
        // Physically contradictory receipts cannot authorize motor force.
        Suspend();
        return out;
    }

    out.Cap = s.CurrentCap;
    const bool reverse = s.SelectedGear == -1;
    const bool forward = s.SelectedGear > 0 &&
        s.SelectedGear <= AutomaticTransmission::ForwardGearCount;
    const double measuredSpeed = s.ForwardCmPerSecond;
    const double request = std::abs(s.RequestedForwardForce) / s.MassKg;
    const int direction = s.RequestedForwardForce < 0.0 ? -1 : 1;
    const double available = s.CurrentCap.AvailableForwardForce / s.MassKg;
    out.EndAvailableAcceleration = available;
    if (!FiniteRange(std::abs(measuredSpeed), MinRollingSpeedCmPerSecond, 15000.01) ||
        !ground.HasDriveContact || rear.Limit <= 0.0 ||
        std::abs(s.Contact.ChassisVerticalSpeedCmPerSecond) > MaxRollingVerticalCmPerSecond ||
        request <= CapacityFractionEpsilon ||
        measuredSpeed * direction <= 0.0 ||
        s.Shifting || (direction < 0 ? !reverse : !forward))
    {
        // This is an ordinary rolling-only supplement. Launch, loss of
        // contact, landing, neutral and shifting retain their original owners.
        Suspend();
        out.Phase = SimulationPowerReapplicationPhase::Bypassed;
        return out;
    }

    const double dt = s.Contact.DeltaSeconds;
    const unsigned mask = MeasuredRearMask(s.Contact);
    const bool coherent = HasEpisode && mask != 0 && Epoch == s.ContactEpoch &&
        RearMask == mask && Gear == s.SelectedGear && DriveDirection == direction &&
        std::abs(measuredSpeed - LastMeasuredSpeed) <=
            SpeedJumpNoiseCmPerSecond + MaxRollingSpeedChangePerSecond * dt;
    HasEpisode = true;
    Epoch = s.ContactEpoch;
    RearMask = mask;
    Gear = s.SelectedGear;
    DriveDirection = direction;
    LastMeasuredSpeed = measuredSpeed;
    if (!coherent || !RestrictedEpisode)
    {
        // No recovery from absent/unused evidence. A pedal increase under
        // steady unconstrained grip must not acquire another throttle lag.
        EndAllowance = available;
        RestrictedEpisode = s.CurrentCap.GripLimited;
        out.Phase = coherent ? SimulationPowerReapplicationPhase::Steady
                             : SimulationPowerReapplicationPhase::Baseline;
        return out;
    }

    const auto capacity = AheadBy(EndAllowance, available, dt);
    // Integrate min(request, capacity(t)) directly. Clamping the mean
    // capacity after integrating would over-deliver when the rising limit
    // crosses the current pedal/power request partway through the interval.
    const auto delivered = AheadBy(EndAllowance, std::min(request, available), dt);
    EndAllowance = capacity.End;
    RestrictedEpisode = s.CurrentCap.GripLimited ||
        capacity.End + CapacityFractionEpsilon < available;
    out.EndAvailableAcceleration = capacity.End;
    out.Phase = capacity.Mean + CapacityFractionEpsilon < available
        ? SimulationPowerReapplicationPhase::Recovering
        : SimulationPowerReapplicationPhase::Steady;
    out.Cap.ForceScale = std::min(s.CurrentCap.ForceScale, delivered.Mean / request);
    out.Cap.ForwardForce = s.RequestedForwardForce * out.Cap.ForceScale;
    // Keep the existing physical GripLimited signal. Recovery moderation
    // is a different decision and cannot feed back as fake grip evidence.
    return out;
}
} // namespace latebrake
