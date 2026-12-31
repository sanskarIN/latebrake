#include "AI/RivalRecoveryCorridorHandoff.h"

#include "AI/FleetLineAim.h"
#include "AI/RivalRouteProgress.h"
#include "Track/PlanarFootprintSweep.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace latebrake
{
namespace
{
using Phase = RecoveryCorridorPhase;
constexpr double MaximumPoseErrorCm = 62.0;
constexpr double MaximumMotionResidualCm = 96.0;
constexpr double MaximumYawErrorDegrees = 26.0;
constexpr double MinimumGateRunwayCm = 1240.0;
constexpr double MaximumReverseVelocityCmS = 35.0;
constexpr double MaximumHandledSpeedCmS = 2450.0;
constexpr double MotionForecastSeconds = 0.80;
constexpr double ForecastPaddingCm = 32.0;
constexpr double MinimumLookaheadCm = 570.0;
constexpr double MaximumLookaheadCm = 900.0;
constexpr double ReturnRateCmPerSecond = 470.0;
constexpr double AlignmentToleranceCm = 75.0;
constexpr double StableLateralSpeedCmS = 140.0;
constexpr double HoldThrottle = 0.43;
constexpr double ReturnThrottle = 0.39;
constexpr double MaximumInitialWait = 0.22;

double Dot(CircuitPoint p, CircuitPoint direction) noexcept
{
    return p.X * direction.X + p.Y * direction.Y;
}

CircuitPoint Delta(CircuitPoint a, CircuitPoint b) noexcept
{
    return {a.X - b.X, a.Y - b.Y};
}

bool NearPoint(CircuitPoint a, CircuitPoint b, double radius) noexcept
{
    return std::hypot(a.X - b.X, a.Y - b.Y) <= radius;
}

bool MotionContinuous(CircuitPoint before, CircuitPoint after, CircuitPoint beforeVelocity,
    CircuitPoint afterVelocity, double dt) noexcept
{
    const auto movement = Delta(after, before);
    return std::hypot(movement.X - 0.5 * dt * (beforeVelocity.X + afterVelocity.X),
        movement.Y - 0.5 * dt * (beforeVelocity.Y + afterVelocity.Y)) <= MaximumMotionResidualCm;
}

double HeadingError(CircuitPose pose, const FleetIncomingStraight& road) noexcept
{
    return std::abs(std::remainder(pose.HeadingDegrees - road.Heading, 360.0));
}

bool PathClear(const FleetIncomingStraight& road, const RivalLocalHeadwaySample& s,
               CircuitPoint target) noexcept
{
    if (!FleetLanePoseFitsSlab({target, road.Heading}, road.Slab))
        return false;
    const auto travelled = Delta(target, s.Rival.Position);
    // Check simultaneous padded contact for both the selected corridor and
    // the currently measured body motion. A safe destination alone is not
    // authority to move across the side of the real player's chassis.
    const auto path = SweepPlanarFootprints({s.Rival, s.Leader,
        s.LeaderVelocity.X - travelled.X / MotionForecastSeconds,
        s.LeaderVelocity.Y - travelled.Y / MotionForecastSeconds,
        MotionForecastSeconds, ForecastPaddingCm});
    const auto observed = SweepPlanarFootprints({s.Rival, s.Leader,
        s.LeaderVelocity.X - s.RivalVelocity.X,
        s.LeaderVelocity.Y - s.RivalVelocity.Y,
        MotionForecastSeconds, ForecastPaddingCm});
    return path.Valid && observed.Valid && !path.Intersects && !observed.Intersects;
}

RivalRecoveryCorridorDecision Output(PilotCommand command, Phase phase,
                                     double side = 0.0, double cap = 1.0) noexcept
{
    if (!command.Brake && !command.Arrived && std::isfinite(command.Throttle) &&
        command.Throttle >= 0.0 && command.Throttle <= 1.0)
        command.Throttle = std::min(command.Throttle, cap);
    return {command, phase, side, cap};
}

RivalRecoveryCorridorDecision StopOptional(PilotCommand command, Phase phase) noexcept
{
    command.Steering = 0.0;
    return Output(command, phase, 0.0, 0.0);
}
} // namespace

void RivalRecoveryCorridorHandoff::Reset() noexcept
{
    Gate = -1;
    LastFrame = OwnPlacement = Player = PlayerPlacement = 0;
    Landing = {};
    PriorRival = PriorPlayer = PriorRivalVelocity = PriorPlayerVelocity = {};
    Acquired = Returning = false;
    Elapsed = ClearTime = TargetLane = 0.0;
}

void RivalRecoveryCorridorHandoff::OnVerifiedLateralPlacement(
    int gate, const SingleRivalRecoverySelection& selected, bool accepted,
    std::uint64_t frame, std::uint64_t ownPlacement, std::uint64_t player,
    std::uint64_t playerPlacement) noexcept
{
    Reset();
    if (!accepted || !frame || !player || !ownPlacement ||
        selected.Status != SingleRivalRecoveryStatus::LateralClear ||
        !IsCircuitGate(gate) || std::abs(selected.LateralOffsetCm) < 350.0)
        return;

    CircuitPose expected;
    const auto road = DescribeFleetIncomingStraight(gate);
    if (!TrySingleRivalRecoveryPose(gate, selected.LateralOffsetCm, expected) ||
        !NearPoint(expected.Position, selected.Pose.Position, 1.0) ||
        !FleetLanePoseFitsSlab(selected.Pose, road.Slab) ||
        HeadingError(selected.Pose, road) > 1.0)
        return;

    Gate = gate;
    LastFrame = frame;
    OwnPlacement = ownPlacement;
    Player = player;
    PlayerPlacement = playerPlacement;
    Landing = selected.Pose;
    TargetLane = FleetLaneLateral(road, selected.Pose.Position);
}

RivalRecoveryCorridorDecision RivalRecoveryCorridorHandoff::Apply(
    PilotCommand incoming, const RivalRecoveryCorridorSample& input) noexcept
{
    const auto& s = input.Motion;
    if (!s.Simulation)
    {
        Reset();
        return Output(incoming, Phase::Legacy);
    }
    if (Gate < 0)
        return Output(incoming, Phase::Inactive);
    if (s.NextGate != Gate || !input.WorldFrame || input.WorldFrame <= LastFrame ||
        input.WorldFrame - LastFrame != 1 || input.OwnPlacement != OwnPlacement ||
        s.ActorKey != Player || input.PlayerPlacement != PlayerPlacement ||
        !RivalRouteProgress::HasQualifiedFrameTime(s.FrameSeconds))
    {
        Reset();
        return Output(incoming, Phase::Released);
    }
    LastFrame = input.WorldFrame;
    Elapsed += s.FrameSeconds;
    if (Elapsed > MaximumSeconds || input.HigherPriority || s.Passing ||
        incoming.Arrived ||
        !std::isfinite(incoming.Steering) || std::abs(incoming.Steering) > 1.0 ||
        !std::isfinite(incoming.Throttle) || incoming.Throttle < 0.0 || incoming.Throttle > 1.0)
    {
        Reset();
        return Output(incoming, Phase::Released);
    }

    if (!input.Grounded || !input.FreshPlayer || !s.Qualified)
    {
        if (!Acquired && Elapsed <= MaximumInitialWait)
            return incoming.Brake ? Output(incoming, Phase::BrakeAuthority)
                                  : StopOptional(incoming, Phase::Reacquiring);
        Reset();
        return Output(incoming, Phase::Released);
    }

    const auto road = DescribeFleetIncomingStraight(Gate);
    const double currentAlong = FleetLaneAlong(road, s.Rival.Position);
    const double landingAlong = FleetLaneAlong(road, Landing.Position);
    const double currentLane = FleetLaneLateral(road, s.Rival.Position);
    const double forwardSpeed = Dot(s.RivalVelocity, road.Forward);
    const double rivalSpeed = std::hypot(s.RivalVelocity.X, s.RivalVelocity.Y);
    const double playerSpeed = std::hypot(s.LeaderVelocity.X, s.LeaderVelocity.Y);
    if (!FleetLanePoseFitsSlab(s.Rival, road.Slab) ||
        !IsValidStartGridPose(s.Leader) || !(playerSpeed <= 15000.0) ||
        !(rivalSpeed <= MaximumHandledSpeedCmS) || forwardSpeed < -MaximumReverseVelocityCmS ||
        HeadingError(s.Rival, road) > MaximumYawErrorDegrees ||
        currentAlong > -MinimumGateRunwayCm ||
        currentAlong < landingAlong - MaximumPoseErrorCm ||
        currentAlong > landingAlong + MaximumTravelCm)
    {
        Reset();
        return Output(incoming, Phase::Released);
    }

    const bool first = !Acquired;
    const bool trustworthy = first
        ? NearPoint(s.Rival.Position, Landing.Position, MaximumPoseErrorCm)
        : MotionContinuous(PriorRival, s.Rival.Position, PriorRivalVelocity,
              s.RivalVelocity, s.FrameSeconds) &&
          MotionContinuous(PriorPlayer, s.Leader.Position, PriorPlayerVelocity,
              s.LeaderVelocity, s.FrameSeconds);
    if (!trustworthy)
    {
        Reset();
        return Output(incoming, Phase::Released);
    }
    Acquired = true;
    PriorRival = s.Rival.Position;
    PriorPlayer = s.Leader.Position;
    PriorRivalVelocity = s.RivalVelocity;
    PriorPlayerVelocity = s.LeaderVelocity;
    if (incoming.Brake)
    {
        // Do not spend center clearance during an externally owned brake.
        // Resume from the actual current corridor, never the old merge aim.
        if (Returning)
            TargetLane = currentLane;
        Returning = false;
        ClearTime = 0.0;
        return Output(incoming, Phase::BrakeAuthority);
    }

    const double aimAlong = currentAlong +
        std::clamp(std::max(0.0, forwardSpeed) * MotionForecastSeconds,
                   MinimumLookaheadCm, MaximumLookaheadCm);
    const auto centerAim = FleetLaneWorld(road, aimAlong, 0.0);
    const bool centerClear = PathClear(road, s, centerAim);
    if (!centerClear)
    {
        ClearTime = 0.0;
        if (Returning)
        {
            // If fresh traffic removes center permission, do not swing back
            // to a lane the body has already left. Hold its measured side.
            TargetLane = currentLane;
            Returning = false;
        }
    }
    else if (!first)
    {
        ClearTime = std::min(ClearDwellSeconds, ClearTime + s.FrameSeconds);
        if (ClearTime >= ClearDwellSeconds)
            Returning = true;
    }

    if (Returning && std::abs(currentLane) <= AlignmentToleranceCm &&
        std::abs(Dot(s.RivalVelocity, road.Right)) <= StableLateralSpeedCmS)
    {
        Reset();
        return Output(incoming, Phase::Released);
    }
    if (Returning)
        TargetLane -= std::clamp(TargetLane, -ReturnRateCmPerSecond * s.FrameSeconds,
                                 ReturnRateCmPerSecond * s.FrameSeconds);

    const auto target = FleetLaneWorld(road, aimAlong, TargetLane);
    if (!PathClear(road, s, target))
        return StopOptional(incoming, Phase::WaitingForClearance);

    const auto aim = PlanRivalTurn(s.Rival.Position.X, s.Rival.Position.Y,
        s.Rival.HeadingDegrees * std::numbers::pi / 180.0, rivalSpeed,
        target.X, target.Y, 440.0, false);
    if (aim.Brake || aim.Arrived)
        return StopOptional(incoming, Phase::WaitingForClearance);
    incoming.Steering = std::clamp(aim.Steering, -MaximumSteering, MaximumSteering);
    return Output(incoming, Returning ? Phase::Returning : Phase::Holding, TargetLane,
                  Returning ? ReturnThrottle : HoldThrottle);
}
} // namespace latebrake
