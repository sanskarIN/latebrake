#include "AI/RivalPitBerthPassReservation.h"

#include "AI/FleetLineAim.h"
#include "Racing/RacePitService.h"
#include "Track/PlanarFootprintSweep.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace latebrake
{
namespace
{
using Directive = PitBerthPassDirective;
constexpr double BerthSideInclusionCm = 38.0;
constexpr double BerthEntryBufferCm = 125.0;
constexpr double BerthExitBufferCm = 300.0;
constexpr double PassReservationHorizonSeconds = 1.42;
constexpr double ReturnHorizonSeconds = 0.78;
constexpr double RampSafetySeconds = 0.22;
constexpr double MinimumTraversalSpeedCmS = 330.0;
constexpr double MinimumAimCm = 620.0;
constexpr double MaximumAimCm = 980.0;
constexpr double CenterSweepPaddingCm = 60.0;
constexpr double MaximumCenterSteering = 0.36;

bool Valid(PilotCommand command) noexcept
{
    return std::isfinite(command.Throttle) && command.Throttle >= 0.0 && command.Throttle <= 1.0 &&
        std::isfinite(command.Steering) && std::abs(command.Steering) <= 1.0;
}

bool TraversesReservedBerth(const RivalPitBerthObservation& observed,
    const RivalLocalHeadwaySample& motion, double desiredLane) noexcept
{
    if (!observed.ReservesBerth() || !std::isfinite(desiredLane) ||
        observed.RivalForwardCmS < MinimumTraversalSpeedCmS)
        return false;
    const auto road = DescribeFleetIncomingStraight(motion.NextGate);
    const auto body = MakeStartGridRect(motion.Rival);
    const double halfWidth = StartGridProjectionRadius(body, road.Right.X, road.Right.Y);
    const double halfLength = StartGridProjectionRadius(body, road.Forward.X, road.Forward.Y);
    if (std::abs(desiredLane - observed.BaySideCm) >
        RacePitBayRadiusCm + halfWidth + BerthSideInclusionCm)
        return false;

    const double reach = observed.RivalAlongCm + observed.RivalForwardCmS * PassReservationHorizonSeconds;
    return reach + halfLength >= observed.BayAlongCm - RacePitBayRadiusCm - BerthEntryBufferCm &&
        observed.RivalAlongCm - halfLength <= observed.BayAlongCm + RacePitBayRadiusCm + BerthExitBufferCm;
}

struct ReturnGeometry final
{
    bool Safe = false;
    CircuitPoint Aim{};
};

ReturnGeometry CenterIsClear(const RivalPitBerthObservation& observed,
    const RivalLocalHeadwaySample& motion) noexcept
{
    const auto road = DescribeFleetIncomingStraight(motion.NextGate);
    const double distance = std::clamp(observed.RivalForwardCmS * ReturnHorizonSeconds,
                                        MinimumAimCm, MaximumAimCm);
    const double along = observed.RivalAlongCm + distance;
    if (along >= -680.0) return {};
    const auto to = FleetLaneWorld(road, along, 0.0);
    const CircuitPose target{to, road.Heading};
    if (!FleetLanePoseFitsSlab(target, road.Slab) ||
        !FleetLanePoseFitsSlab(motion.Rival, road.Slab))
        return {};

    // The viewed body must not enter the reserved berth on its return
    // path. For the convex south slab, midpoint and end also check actual
    // padded barriers independently of the player collision observation.
    const auto from = motion.Rival.Position;
    const CircuitPoint middle{(from.X + to.X) * 0.5, (from.Y + to.Y) * 0.5};
    if (!FleetLanePoseFitsSlab({middle, road.Heading}, road.Slab) ||
        IsInRacePitBay(middle.X, middle.Y) || IsInRacePitBay(to.X, to.Y))
        return {};

    const CircuitPoint plannedVelocity{(to.X - from.X) / ReturnHorizonSeconds,
                                       (to.Y - from.Y) / ReturnHorizonSeconds};
    const auto changed = SweepPlanarFootprints({motion.Rival, motion.Leader,
        motion.LeaderVelocity.X - plannedVelocity.X,
        motion.LeaderVelocity.Y - plannedVelocity.Y, ReturnHorizonSeconds, CenterSweepPaddingCm});
    const auto carry = SweepPlanarFootprints({motion.Rival, motion.Leader,
        motion.LeaderVelocity.X - motion.RivalVelocity.X,
        motion.LeaderVelocity.Y - motion.RivalVelocity.Y, RampSafetySeconds, CenterSweepPaddingCm});
    return {changed.Valid && carry.Valid && !changed.Intersects && !carry.Intersects, to};
}

RivalPitBerthPassDecision PassThrough(RivalPassOutput prior, RivalPitBerthObservation reading) noexcept
{
    return {prior, Directive::Unmodified, reading};
}
} // namespace

void RivalPitBerthPassReservation::Reset() noexcept
{
    Evidence.Reset();
    CenterContinuity = 0.0;
    PriorWorldFrame = PriorRivalPlacement = PriorPlayerPlacement = PriorActor = 0;
    PriorGate = -1;
}

RivalPitBerthPassDecision RivalPitBerthPassReservation::Apply(
    PilotCommand route, RivalPassOutput proposed, const RivalPitBerthFrame& frame,
    bool previouslyPassing) noexcept
{
    const auto observation = Evidence.Observe(frame);
    const auto& motion = frame.Motion;
    const bool continuity = frame.WorldFrame && frame.WorldFrame > PriorWorldFrame &&
        frame.WorldFrame - PriorWorldFrame == 1 &&
        frame.RivalPlacement == PriorRivalPlacement &&
        frame.PlayerPlacement == PriorPlayerPlacement &&
        motion.ActorKey == PriorActor && motion.NextGate == PriorGate;
    if (!continuity) CenterContinuity = 0.0;
    if (frame.WorldFrame > PriorWorldFrame)
    {
        PriorWorldFrame = frame.WorldFrame;
        PriorRivalPlacement = frame.RivalPlacement;
        PriorPlayerPlacement = frame.PlayerPlacement;
        PriorActor = motion.ActorKey;
        PriorGate = motion.NextGate;
    }

    if (!motion.Simulation || !proposed.Passing || !Valid(route) || !Valid(proposed.Command) ||
        route.Brake || route.Arrived || proposed.Command.Brake || proposed.Command.Arrived ||
        !TraversesReservedBerth(observation, motion, proposed.TargetLaneOffsetCm))
    {
        CenterContinuity = 0.0;
        return PassThrough(proposed, observation);
    }

    if (!previouslyPassing)
    {
        CenterContinuity = 0.0;
        // Keep the original route and any lower propulsion already selected.
        // No new steer target is granted from this denial.
        route.Throttle = std::min(route.Throttle, proposed.Command.Throttle);
        return {{route, false, 0.0}, Directive::DeclineNew, observation};
    }

    const auto returnGeometry = CenterIsClear(observation, motion);
    CenterContinuity = returnGeometry.Safe && continuity
        ? std::min(CenterClearSeconds, CenterContinuity + motion.FrameSeconds) : 0.0;
    if (CenterContinuity >= CenterClearSeconds)
    {
        const auto motionPlan = PlanRivalTurn(motion.Rival.Position.X, motion.Rival.Position.Y,
            motion.Rival.HeadingDegrees * std::numbers::pi / 180.0,
            std::hypot(motion.RivalVelocity.X, motion.RivalVelocity.Y),
            returnGeometry.Aim.X, returnGeometry.Aim.Y, 440.0, false);
        if (!motionPlan.Brake && !motionPlan.Arrived)
        {
            route.Steering = std::clamp(motionPlan.Steering, -MaximumCenterSteering, MaximumCenterSteering);
            route.Throttle = std::min(route.Throttle, proposed.Command.Throttle);
            return {{route, false, 0.0}, Directive::ReturnToCenter, observation};
        }
    }
    // Do not force a merge into the player. Keep the passing owner
    // identity for the existing traffic logic but neutralize optional drive
    // and steer; no new mechanical brake or route/score result is issued.
    proposed.Command.Throttle = 0.0;
    proposed.Command.Steering = 0.0;
    return {proposed, Directive::HoldCommitted, observation};
}
} // namespace latebrake
