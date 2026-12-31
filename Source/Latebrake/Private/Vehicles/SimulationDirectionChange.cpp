#include "Vehicles/SimulationDirectionChange.h"

#include "Vehicles/SimulationDriveDelivery.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
constexpr double DemandDeadband = 0.02;
constexpr double NearStopSpeed = MinOpposingThresholdCmPerSecond;
constexpr double NearStopConfirmation = 0.09;
constexpr double ConfirmationEpsilon = 1.0e-9;
// Discontinuity detection, NOT a simulated physical acceleration. Leave
// room for measurement noise and scripted collisions; ambiguous samples
// may shed authority but cannot authorize a new direction.
constexpr double FreshOpposedCrawlTolerance = 5.0; // cm/s
constexpr double SpeedJumpFloor = 30.0;
constexpr double AcceptedSpeedChangePerSecond = 4000.0;

bool InRange(double value, double low, double high) noexcept
{
    return std::isfinite(value) && value >= low && value <= high;
}
} // namespace

void SimulationDirectionChange::Suspend() noexcept
{
    EngineBrake.Suspend();
    PreviousEpoch = 0;
    PreviousSpeed = 0.0;
    NearStopSeconds = 0.0;
    PreviousDemand = 0;
    HasObservation = false;
    ReversalPending = false;
    ConfirmedNearStop = false;
}

SimulationDirectionOutput SimulationDirectionChange::Advance(
    const SimulationDirectionSample& s) noexcept
{
    const auto contact = EvaluateChassisGroundContact(s.Contact);
    if (!contact.Valid ||
        !InRange(s.PlanarCmPerSecond, 0.0, 15000.0) ||
        !InRange(s.ForwardCmPerSecond, -s.PlanarCmPerSecond - 0.01,
            s.PlanarCmPerSecond + 0.01) ||
        !InRange(s.MassKg, 100.0, 15000.0) ||
        !InRange(s.EffectiveThrottle, -1.0, 1.0) ||
        !InRange(s.GripScale, 0.05, 4.0) ||
        !InRange(s.LoadTractionCeiling, 0.0, 1.0) ||
        !InRange(s.RelativeRearGripCeiling, 0.0, 1.0))
    {
        Suspend();
        return {};
    }

    SimulationDirectionOutput out;
    out.Valid = true;
    const auto rear = EvaluateDrivenChassisContact(s.Contact);
    if (!rear.Valid || !contact.HasDriveContact || rear.Limit <= 0.0)
    {
        Suspend();
        return out;
    }

    if (s.BrakeHeld)
    {
        Suspend();
        out.Phase = SimulationDirectionPhase::BrakePriority;
        return out;
    }
    if (std::abs(s.EffectiveThrottle) < DemandDeadband)
    {
        Suspend();
        out.Phase = SimulationDirectionPhase::Coasting;
        return out;
    }

    const int demand = s.EffectiveThrottle < 0.0 ? -1 : 1;
    const double travelInDemandDirection = s.ForwardCmPerSecond * demand;
    const double dt = s.Contact.DeltaSeconds;
    const bool sameEpoch = HasObservation && PreviousEpoch == s.ContactEpoch;
    const bool sameDemand = sameEpoch && PreviousDemand == demand;
    const bool discontinuity = sameEpoch &&
        std::abs(s.ForwardCmPerSecond - PreviousSpeed) >
            SpeedJumpFloor + AcceptedSpeedChangePerSecond * dt;
    const bool bothNearStop = sameDemand &&
        std::abs(PreviousSpeed) < NearStopSpeed &&
        std::abs(s.ForwardCmPerSecond) < NearStopSpeed;

    if (!sameDemand || discontinuity)
    {
        NearStopSeconds = 0.0;
        ReversalPending = false;
        ConfirmedNearStop = false;
    }
    HasObservation = true;
    PreviousEpoch = s.ContactEpoch;
    PreviousSpeed = s.ForwardCmPerSecond;
    PreviousDemand = demand;

    if (travelInDemandDirection <= -NearStopSpeed)
    {
        NearStopSeconds = 0.0;
        ReversalPending = true;
        ConfirmedNearStop = false;
        // Existing rear-axle brake approximation, now used in the actual
        // game. Feed its normalized deceleration to the common grip
        // budget and never rescale the physical force on dispatch.
        const double rearCeiling = std::min({rear.Limit, s.LoadTractionCeiling,
            contact.ContactTractionScale * s.RelativeRearGripCeiling});
        const auto requested = CalculateOpposingThrottleBraking({
            dt, s.ForwardCmPerSecond, s.PlanarCmPerSecond, s.MassKg,
            s.EffectiveThrottle, s.GripScale, rearCeiling,
            contact.ContactTractionScale, false, false}, NearStopSpeed);
        if (!requested.Valid)
        {
            Suspend();
            return {};
        }
        const auto shaped = EngineBrake.Advance({
            s.Contact, s.ContactEpoch, s.ForwardCmPerSecond, s.MassKg, requested,
            discontinuity || !sameDemand});
        out.Brake = shaped.Delivered;
        out.Phase = SimulationDirectionPhase::OppositePedalBraking;
        return out;
    }
    // The measured direction controller owns the near-stop/neutral phase.
    // It can never inherit a retarding torque into propulsion or service brake.
    EngineBrake.Suspend();
    if (!sameDemand && travelInDemandDirection < -FreshOpposedCrawlTolerance)
    {
        // A fresh command or rear-contact epoch may be an interrupted
        // reversal. No old dwell can authorize power during opposed crawl.
        ReversalPending = true;
    }
    if (discontinuity)
    {
        // Keep one conservative boundary after a velocity jump. The new
        // observation is a baseline, never proof the reversal completed.
        ReversalPending = true;
        out.Phase = SimulationDirectionPhase::Discontinuity;
        return out;
    }
    if (travelInDemandDirection >= NearStopSpeed)
    {
        // Measured motion already agrees with driver demand. No artificial
        // hold once the chassis is demonstrably travelling the new way.
        ReversalPending = false;
        ConfirmedNearStop = false;
        NearStopSeconds = 0.0;
    }

    if (ReversalPending && !ConfirmedNearStop)
    {
        out.Phase = SimulationDirectionPhase::ConfirmingNearStop;
        if (bothNearStop)
        {
            NearStopSeconds = std::min(NearStopConfirmation, NearStopSeconds + dt);
        }
        else
        {
            NearStopSeconds = 0.0;
        }
        // The final qualifying frame still applies no propulsion: inspection
        // of a frame endpoint cannot authorize torque retroactively.
        ConfirmedNearStop = NearStopSeconds + ConfirmationEpsilon >=
            NearStopConfirmation;
        out.EndNearStopSeconds = NearStopSeconds;
        return out;
    }

    out.Phase = SimulationDirectionPhase::Propulsion;
    out.EndNearStopSeconds = NearStopSeconds;
    return out;
}
} // namespace latebrake

// Rear engine-brake application/release for the same direction provider.
namespace latebrake
{
namespace
{
constexpr double BrakeRiseCmPerSecondCubed = 5000.0;
constexpr double NearStopReleaseBandCmPerSecond = 100.0;
constexpr double EvidenceTolerance = 1.0e-8;

unsigned AcceptedRearMask(const ChassisGroundContactSample& validated) noexcept
{
    unsigned mask = 0;
    for (unsigned i = 2; i < validated.Probes.size(); ++i)
    {
        const auto& p = validated.Probes[i];
        if (p.Hit && p.DistanceCm <= ChassisContactMaximumSupportedHeightCm &&
            p.GroundNormalZ >= ChassisContactMinimumGroundNormalZ)
            mask |= 1u << i;
    }
    return mask;
}

bool FiniteRange(double value, double minimum, double maximum) noexcept
{
    return std::isfinite(value) && minimum <= value && value <= maximum;
}

bool Near(double a, double b) noexcept
{
    return std::abs(a - b) <= EvidenceTolerance *
        std::max({1.0, std::abs(a), std::abs(b)});
}

struct RetardingStep final
{
    double Mean = 0.0;
    double End = 0.0;
};

RetardingStep AdvanceRetardingStep(double last, double target, double dt) noexcept
{
    // No old force may survive a lower current grip/command/stop ceiling.
    // Integrate the upward linear slew and the remaining constant portion
    // exactly, rather than using the last endpoint for the entire frame.
    const double start = std::min(last, target);
    const double riseTime = std::min(dt,
        (target - start) / BrakeRiseCmPerSecondCubed);
    const double end = std::min(target, start + riseTime * BrakeRiseCmPerSecondCubed);
    const double mean = (riseTime * (start + end) * .5 + (dt - riseTime) * end) / dt;
    return {std::clamp(mean, start, end), end};
}

double StopTaper(double signedSpeed) noexcept
{
    const double excess = std::max(0.0,
        std::abs(signedSpeed) - MinOpposingThresholdCmPerSecond);
    // A square-root end taper is continuous at the handoff but not an
    // asymptotic proportional crawl: positive residual speed within the
    // band has a finite-time settling envelope. Chaos/road load still own
    // actual motion; this never moves the vehicle or chooses a direction.
    return std::sqrt(std::min(1.0, excess / NearStopReleaseBandCmPerSecond));
}
} // namespace

void SimulationEngineBrakeBlend::Suspend() noexcept
{
    HasEndpoint = false;
    Epoch = 0;
    RearMask = 0;
    TravelSign = 0;
    EndDeceleration = 0.0;
}

SimulationEngineBrakeFrame SimulationEngineBrakeBlend::Advance(
    const SimulationEngineBrakeSample& s) noexcept
{
    SimulationEngineBrakeFrame out;
    // A bad or unavailable *amount* must not turn an already qualified
    // opposed command into a propulsion grant in the direction policy.
    out.Delivered.Valid = s.Requested.Valid;
    out.Delivered.OpposingThrottle = s.Requested.Valid && s.Requested.OpposingThrottle;
    if (!out.Delivered.OpposingThrottle)
    {
        Suspend();
        out.EvidenceValid = s.Requested.Valid;
        return out;
    }

    const auto ground = EvaluateChassisGroundContact(s.Contact);
    const auto rear = EvaluateDrivenChassisContact(s.Contact);
    const double speed = std::abs(s.ForwardCmPerSecond);
    constexpr double maxNominal = 2.0 * SimulationOpposingThrottleDeceleration;
    const auto& request = s.Requested;
    if (!ground.Valid || !rear.Valid ||
        !FiniteRange(speed, MinOpposingThresholdCmPerSecond, 15000.01) ||
        !FiniteRange(s.MassKg, 100.0, 15000.0) ||
        !FiniteRange(request.DecelerationCmPerSecondSquared, 0.0,
            maxNominal * rear.Limit + EvidenceTolerance) ||
        !std::isfinite(request.ForwardForce) ||
        !FiniteRange(request.WholeBodyBudgetDeceleration, 0.0, maxNominal + EvidenceTolerance) ||
        !Near(request.ForwardForce, -std::copysign(
            s.MassKg * request.DecelerationCmPerSecondSquared, s.ForwardCmPerSecond)) ||
        !Near(request.DecelerationCmPerSecondSquared,
            request.WholeBodyBudgetDeceleration * ground.ContactTractionScale))
    {
        Suspend();
        return out;
    }

    out.EvidenceValid = true;
    if (!ground.HasDriveContact || rear.Limit <= 0.0 ||
        request.DecelerationCmPerSecondSquared <= 0.0)
    {
        Suspend();
        return out;
    }

    const unsigned mask = AcceptedRearMask(s.Contact);
    const int direction = s.ForwardCmPerSecond > 0.0 ? 1 : -1;
    const bool continuous = HasEndpoint && !s.DirectionSampleDiscontinuous &&
        Epoch == s.ContactEpoch && TravelSign == direction && (RearMask & mask) != 0;
    HasEndpoint = true;
    Epoch = s.ContactEpoch;
    TravelSign = direction;
    RearMask = mask;
    if (!continuous)
    {
        // A first/re-acquired or discontinuous endpoint does not certify an
        // elapsed loaded interval. It still preserves the motor interlock.
        EndDeceleration = 0.0;
        out.Phase = SimulationEngineBrakePhase::ContactBaseline;
        return out;
    }

    const double taper = StopTaper(s.ForwardCmPerSecond);
    const double target = request.DecelerationCmPerSecondSquared * taper;
    const auto step = AdvanceRetardingStep(EndDeceleration, target,
        s.Contact.DeltaSeconds);
    EndDeceleration = step.End;
    out.EndRetardingDeceleration = step.End;
    out.Phase = taper < 1.0 ? SimulationEngineBrakePhase::StopTaper :
        step.End < target ? SimulationEngineBrakePhase::Applying :
        SimulationEngineBrakePhase::Stable;
    out.Delivered.DecelerationCmPerSecondSquared = step.Mean;
    out.Delivered.ForwardForce = -std::copysign(s.MassKg * step.Mean,
        s.ForwardCmPerSecond);
    // Re-create the receipt from the exact delivered amount, not the old
    // demand. Dispatch consumes it once and the lateral circle reserves it.
    out.Delivered.WholeBodyBudgetDeceleration = step.Mean / ground.ContactTractionScale;
    return out;
}
} // namespace latebrake
