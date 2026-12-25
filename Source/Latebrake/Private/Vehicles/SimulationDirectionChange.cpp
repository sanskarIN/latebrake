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
        out.Brake = CalculateOpposingThrottleBraking({
            dt, s.ForwardCmPerSecond, s.PlanarCmPerSecond, s.MassKg,
            s.EffectiveThrottle, s.GripScale, rearCeiling,
            contact.ContactTractionScale, false, false}, NearStopSpeed);
        if (!out.Brake.Valid)
        {
            Suspend();
            return {};
        }
        out.Phase = SimulationDirectionPhase::OppositePedalBraking;
        return out;
    }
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
