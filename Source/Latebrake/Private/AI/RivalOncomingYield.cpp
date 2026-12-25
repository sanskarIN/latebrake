#include "AI/RivalOncomingYield.h"

#include "AI/FleetLineAim.h"
#include "AI/RivalRouteProgress.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace latebrake
{
namespace
{
using Phase = OncomingYieldPhase;
constexpr double EngageDistanceCm = 1520.0;
constexpr double MaximumEngageDistanceCm = 3650.0;
constexpr double MinimumEarlySeconds = 0.69;
constexpr double SteeringLimit = 0.45;
constexpr double ProgressTimeSeconds = 0.64;
constexpr double RequiredProgressCm = 94.0;
constexpr double StateResidualCm = 90.0;
constexpr double RearClearanceCm = 685.0;
constexpr double DepartureDistanceCm = 1750.0;
constexpr double ReturnRateCmS = 450.0;
constexpr double CenterToleranceCm = 65.0;
constexpr double StableSideSpeedCmS = 140.0;
constexpr double ForecastWhenReleasingSeconds = 0.48;

double Dot(CircuitPoint p, CircuitPoint axis) noexcept
{
    return p.X * axis.X + p.Y * axis.Y;
}

bool MotionContinuous(CircuitPoint a, CircuitPoint b, CircuitPoint va,
    CircuitPoint vb, double dt) noexcept
{
    return std::hypot(b.X - a.X - (va.X + vb.X) * 0.5 * dt,
                      b.Y - a.Y - (va.Y + vb.Y) * 0.5 * dt) <= StateResidualCm;
}

bool Valid(PilotCommand p) noexcept
{
    return std::isfinite(p.Throttle) && p.Throttle >= 0.0 && p.Throttle <= 1.0 &&
           std::isfinite(p.Steering) && std::abs(p.Steering) <= 1.0;
}

bool HasPassedOrDeparted(const OncomingRoadPair& observation) noexcept
{
    const double projected = observation.PlayerAheadCm +
        ForecastWhenReleasingSeconds * observation.RelativeForwardCmS;
    const bool reallyBehind =
        std::max(observation.PlayerAheadCm, projected) < -RearClearanceCm;
    const bool projectedFarAhead = !observation.Opposing &&
        std::min(observation.PlayerAheadCm, projected) > DepartureDistanceCm &&
        observation.RelativeForwardCmS >= 0.0;
    return reallyBehind || projectedFarAhead;
}

RivalOncomingYieldDecision Output(PilotCommand command, Phase phase,
    double lane = 0.0, double cap = 1.0) noexcept
{
    if (!command.Brake && !command.Arrived && Valid(command))
        command.Throttle = std::min(command.Throttle, cap);
    return {command, phase, lane, cap};
}

RivalOncomingYieldDecision PauseOptional(PilotCommand command) noexcept
{
    command.Steering = 0.0;
    return Output(command, Phase::Waiting, 0.0, 0.0);
}

RivalOncomingYieldDecision Guide(PilotCommand incoming, const RivalLocalHeadwaySample& motion,
    const OncomingCorridorCandidate& planned, Phase phase) noexcept
{
    const auto plannedSteering = PlanRivalTurn(motion.Rival.Position.X, motion.Rival.Position.Y,
        motion.Rival.HeadingDegrees * std::numbers::pi / 180.0,
        std::hypot(motion.RivalVelocity.X, motion.RivalVelocity.Y),
        planned.SteeringAim.X, planned.SteeringAim.Y, 440.0, false);
    if (plannedSteering.Brake || plannedSteering.Arrived)
        return PauseOptional(incoming);
    incoming.Steering = std::clamp(plannedSteering.Steering, -SteeringLimit, SteeringLimit);
    return Output(incoming, phase, planned.LaneCm,
        phase == Phase::Returning ? 0.48 : 0.39);
}
} // namespace

void RivalOncomingYield::Reset() noexcept
{
    Prior = {};
    HasPrior = false;
    ClearProgress();
    State = OncomingYieldPhase::Observing;
}

void RivalOncomingYield::ClearProgress() noexcept
{
    CandidateLane = TargetLane = StartedFromLane = 0.0;
    PaceWatch = CandidateSeconds = ClearSeconds = ActiveSeconds = 0.0;
}

bool RivalOncomingYield::OwnsLane() const noexcept
{
    return State == OncomingYieldPhase::Guiding || State == OncomingYieldPhase::Waiting ||
           State == OncomingYieldPhase::Returning;
}

bool RivalOncomingYield::SameScope(const RivalOncomingYieldSample& input) const noexcept
{
    return Prior.RivalPlacement == input.RivalPlacement &&
        Prior.PlayerPlacement == input.PlayerPlacement &&
        Prior.Motion.NextGate == input.Motion.NextGate &&
        Prior.Motion.ActorKey == input.Motion.ActorKey;
}

RivalOncomingYieldDecision RivalOncomingYield::Apply(
    PilotCommand incoming, const RivalOncomingYieldSample& input) noexcept
{
    const auto& motion = input.Motion;
    if (!motion.Simulation)
    {
        Reset();
        return Output(incoming, Phase::Legacy);
    }
    if (!input.WorldFrame || input.WorldFrame <= Prior.WorldFrame)
    {
        if (State != Phase::Retired)
            State = OwnsLane() ? Phase::Retired : Phase::Observing;
        HasPrior = false;
        ClearProgress();
        return Output(incoming, Phase::Unavailable);
    }
    if (!SameScope(input))
        Reset();

    const bool continuous = HasPrior && input.WorldFrame - Prior.WorldFrame == 1 &&
        MotionContinuous(Prior.Motion.Rival.Position, motion.Rival.Position,
            Prior.Motion.RivalVelocity, motion.RivalVelocity, motion.FrameSeconds) &&
        MotionContinuous(Prior.Motion.Leader.Position, motion.Leader.Position,
            Prior.Motion.LeaderVelocity, motion.LeaderVelocity, motion.FrameSeconds);
    Prior = input;
    HasPrior = true;
    if (State == Phase::Retired)
        return Output(incoming, State);
    if (!input.QualifiedGroundedPair || input.HigherPriority ||
        incoming.Brake || incoming.Arrived || !Valid(incoming) ||
        !RivalRouteProgress::HasQualifiedFrameTime(motion.FrameSeconds))
    {
        State = OwnsLane() ? Phase::Retired : Phase::Observing;
        ClearProgress();
        return Output(incoming, Phase::Unavailable);
    }

    const auto observation = DescribeOncomingRoadPair(motion);
    if (!observation.Available || !continuous)
    {
        State = OwnsLane() ? Phase::Retired : Phase::Observing;
        ClearProgress();
        return Output(incoming, Phase::Unavailable);
    }
    const double dt = motion.FrameSeconds;
    if (!OwnsLane())
    {
        const bool early = observation.Opposing && observation.PredictedConflict &&
            observation.PlayerAheadCm >= EngageDistanceCm &&
            observation.PlayerAheadCm <= MaximumEngageDistanceCm &&
            observation.FirstContactSeconds >= MinimumEarlySeconds;
        if (!early)
        {
            ClearProgress();
            return Output(incoming, Phase::Observing);
        }
        const auto desired = ChooseOncomingCorridor(motion, observation);
        if (!desired.Available())
        {
            ClearProgress();
            return Output(incoming, Phase::Observing);
        }
        if (CandidateLane != desired.LaneCm)
        {
            CandidateLane = desired.LaneCm;
            CandidateSeconds = 0.0;
            return Output(incoming, Phase::Observing);
        }
        CandidateSeconds = std::min(ObserveSeconds, CandidateSeconds + dt);
        if (CandidateSeconds < ObserveSeconds)
            return Output(incoming, Phase::Observing);

        State = Phase::Guiding;
        StartedFromLane = observation.RivalLaneCm;
        TargetLane = desired.LaneCm;
    }

    ActiveSeconds += dt;
    if (ActiveSeconds >= MaximumActivitySeconds)
    {
        State = Phase::Retired;
        return Output(incoming, State);
    }

    if (State != Phase::Returning)
    {
        if (HasPassedOrDeparted(observation) && ScreenOncomingCorridor(motion, 0.0).Available())
        {
            ClearSeconds = std::min(ClearanceSeconds, ClearSeconds + dt);
            if (ClearSeconds >= ClearanceSeconds)
                State = Phase::Returning;
        }
        else
            ClearSeconds = 0.0;
    }

    if (State == Phase::Returning)
    {
        if (!HasPassedOrDeparted(observation) || !ScreenOncomingCorridor(motion, 0.0).Available())
        {
            State = Phase::Waiting;
            TargetLane = std::clamp(observation.RivalLaneCm, -OncomingLaneOffsetCm, OncomingLaneOffsetCm);
            ClearSeconds = 0.0;
            return PauseOptional(incoming);
        }
        const auto road = DescribeFleetIncomingStraight(motion.NextGate);
        if (std::abs(observation.RivalLaneCm) <= CenterToleranceCm &&
            std::abs(Dot(motion.RivalVelocity, road.Right)) <= StableSideSpeedCmS)
        {
            State = Phase::Retired;
            return Output(incoming, State);
        }
        TargetLane -= std::clamp(TargetLane, -ReturnRateCmS * dt, ReturnRateCmS * dt);
    }
    else
    {
        PaceWatch += dt;
        const double correctSign = std::copysign(1.0, TargetLane - StartedFromLane);
        const double observedProgress = (observation.RivalLaneCm - StartedFromLane) * correctSign;
        if (PaceWatch >= ProgressTimeSeconds && observedProgress < RequiredProgressCm &&
            std::abs(TargetLane - observation.RivalLaneCm) > CenterToleranceCm)
        {
            // Engine may not physically follow an optional aim. Never
            // keep feeding a fictional same-lane avoidance when it doesn't.
            State = Phase::Waiting;
            return PauseOptional(incoming);
        }
    }

    const auto planned = ScreenOncomingCorridor(motion, TargetLane);
    if (!planned.Available())
    {
        State = Phase::Waiting;
        return PauseOptional(incoming);
    }
    if (State == Phase::Waiting) State = Phase::Guiding;
    const auto decision = Guide(incoming, motion, planned, State);
    State = decision.Phase;
    return decision;
}
} // namespace latebrake
