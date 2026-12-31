#include "Vehicles/SimulationImpactRecovery.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
// Normal impulse / actual chassis mass is an equivalent delta-speed, NOT
// measured wheel slip, closing speed or an estimate of structural damage.
constexpr double StrongImpulsePerMassCmPerSecond = 1050.0;
constexpr double MinimumHoldSeconds = 0.16;
constexpr double MinimumSettledSeconds = 0.18;
constexpr double MinimumNeutralSeconds = 0.08;
constexpr double NeutralPedalMagnitude = 0.045;
constexpr double TimeEpsilon = 1.0e-9;
constexpr double MaximumMeasuredPlanarSpeed = 15000.0;
constexpr double MaxSettledYaw = 1.0; // rad/s
constexpr double MaxSettledVerticalSpeed = 100.0;
constexpr double UsefulLateralFloor = 115.0;
constexpr double UsefulLateralFraction = 0.28;
constexpr double MaxObservedYaw = 40.0;

bool FrontAndRear(unsigned contactMask) noexcept
{
    return (contactMask & 3u) != 0u && (contactMask & 12u) != 0u;
}

unsigned SupportedProbes(const ChassisGroundContactSample& valid) noexcept
{
    unsigned mask = 0;
    for (unsigned index = 0; index < valid.Probes.size(); ++index)
    {
        const auto& p = valid.Probes[index];
        if (p.Hit && p.DistanceCm <= ChassisContactMaximumSupportedHeightCm &&
            p.GroundNormalZ >= ChassisContactMinimumGroundNormalZ)
        {
            mask |= 1u << index;
        }
    }
    return mask;
}

bool TimeReached(double tracked, double required) noexcept
{
    return tracked + TimeEpsilon >= required;
}
} // namespace

void SimulationImpactRecovery::Suspend() noexcept
{
    HasKinematics = false;
    LastSupportStable = false;
    LastNeutral = false;
    LastEpoch = 0;
    LastMask = 0;
    PriorLongitudinal = 0.0;
    PriorLateral = 0.0;
    PriorYaw = 0.0;
    Settled = 0.0;
    Neutral = 0.0;
}

void SimulationImpactRecovery::Reset() noexcept
{
    Suspend();
    Pending = false;
    LiveHold = 0.0;
    ContactCooldown = 0.0;
}

bool SimulationImpactRecovery::ObserveImpact(ArcadeImpactSample impact) noexcept
{
    // The same physical sample envelope as the existing live damage rule,
    // independent of whether the *persistent* damage counter is saturated.
    // Repeated callbacks for one contact cannot endlessly extend the hold.
    if (ContactCooldown > TimeEpsilon ||
        !ArcadeCollisionDamage::QualifiesPhysicalImpact(impact) ||
        impact.NormalImpulseKgCmPerSecond / impact.ChassisMassKg <
            StrongImpulsePerMassCmPerSecond)
    {
        return false;
    }
    Pending = true;
    LiveHold = 0.0;
    ContactCooldown = ArcadeCollisionDamage::ContactCooldownSeconds;
    Suspend();
    return true;
}

SimulationImpactRecoveryOutput SimulationImpactRecovery::Advance(
    const SimulationImpactRecoverySample& s) noexcept
{
    SimulationImpactRecoveryOutput out;
    // Unaffected cars do not repeat contact analysis in the ordinary tick.
    if (!Pending && ContactCooldown <= TimeEpsilon)
        return out;

    out.AllowsPropulsion = !Pending;
    if (Pending)
    {
        out.Phase = SimulationImpactRecoveryPhase::ImpactHold;
        out.LiveHoldSeconds = LiveHold;
    }

    const auto contact = EvaluateChassisGroundContact(s.Contact);
    const double planarSpeed = std::hypot(s.LongitudinalCmPerSecond, s.LateralCmPerSecond);
    if (!contact.Valid ||
        !std::isfinite(planarSpeed) || planarSpeed > MaximumMeasuredPlanarSpeed ||
        !std::isfinite(s.YawRadiansPerSecond) ||
        std::abs(s.YawRadiansPerSecond) > MaxObservedYaw ||
        !std::isfinite(s.RequestedThrottle) || std::abs(s.RequestedThrottle) > 1.0)
    {
        Suspend();
        return out;
    }
    const double dt = s.Contact.DeltaSeconds;
    ContactCooldown = std::max(0.0, ContactCooldown - dt);
    if (!Pending)
        return out;

    const unsigned mask = SupportedProbes(s.Contact);
    const bool stable = contact.SupportingProbes >= 3 && FrontAndRear(mask) &&
        std::abs(s.Contact.ChassisVerticalSpeedCmPerSecond) <= MaxSettledVerticalSpeed &&
        std::abs(s.YawRadiansPerSecond) <= MaxSettledYaw &&
        std::abs(s.LateralCmPerSecond) <= std::max(UsefulLateralFloor,
            UsefulLateralFraction * std::abs(s.LongitudinalCmPerSecond));
    const bool neutralInput = std::abs(s.RequestedThrottle) <= NeutralPedalMagnitude;
    const bool sameEpoch = HasKinematics && LastEpoch == s.ContactEpoch;
    const bool coherent = sameEpoch &&
        std::abs(s.LongitudinalCmPerSecond - PriorLongitudinal) <= 70.0 + 3500.0 * dt &&
        std::abs(s.LateralCmPerSecond - PriorLateral) <= 70.0 + 3500.0 * dt &&
        std::abs(s.YawRadiansPerSecond - PriorYaw) <= 0.20 + 8.0 * dt;
    const bool settledInterval = coherent && stable && LastSupportStable &&
        FrontAndRear(mask & LastMask);

    const bool heldAtIntervalStart = TimeReached(LiveHold, MinimumHoldSeconds);
    if (sameEpoch)
        LiveHold = std::min(MinimumHoldSeconds, LiveHold + dt);
    // Each stage uses only complete observed intervals. A discontinuity,
    // swapped support, airborne frame or changed epoch discards settling
    // and pedal evidence, but can never erase an outstanding interlock.
    const bool settledAtIntervalStart = TimeReached(Settled, MinimumSettledSeconds);
    if (settledInterval && heldAtIntervalStart)
        Settled = std::min(MinimumSettledSeconds, Settled + dt);
    else
        Settled = 0.0;
    if (settledInterval && settledAtIntervalStart && neutralInput && LastNeutral)
        Neutral = std::min(MinimumNeutralSeconds, Neutral + dt);
    else
        Neutral = 0.0;

    HasKinematics = true;
    LastEpoch = s.ContactEpoch;
    LastMask = mask;
    LastSupportStable = stable;
    LastNeutral = neutralInput;
    PriorLongitudinal = s.LongitudinalCmPerSecond;
    PriorLateral = s.LateralCmPerSecond;
    PriorYaw = s.YawRadiansPerSecond;

    out.LiveHoldSeconds = LiveHold;
    out.SettledSeconds = Settled;
    out.NeutralSeconds = Neutral;
    if (!TimeReached(LiveHold, MinimumHoldSeconds))
        out.Phase = SimulationImpactRecoveryPhase::ImpactHold;
    else if (!TimeReached(Settled, MinimumSettledSeconds))
        out.Phase = SimulationImpactRecoveryPhase::Settling;
    else if (!TimeReached(Neutral, MinimumNeutralSeconds))
        out.Phase = SimulationImpactRecoveryPhase::AwaitingNeutral;
    else
    {
        // This frame still sends no propulsion. The already shipped clutch
        // controller owns the rate of subsequent power recoupling.
        Pending = false;
        out.Phase = SimulationImpactRecoveryPhase::HandbackConfirmed;
    }
    return out;
}
} // namespace latebrake
