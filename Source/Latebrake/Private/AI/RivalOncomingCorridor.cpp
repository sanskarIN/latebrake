#include "AI/RivalOncomingCorridor.h"

#include "AI/FleetLineAim.h"
#include "Track/PlanarFootprintSweep.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace latebrake
{
namespace
{
constexpr double MinimumRoadLengthCm = 4800.0;
constexpr double RoadEntryInsetCm = 450.0;
constexpr double CornerRunwayCm = 1100.0;
constexpr double MaxRivalYaw = 26.0;
constexpr double MaxPlayerYaw = 34.0;
constexpr double MaxRoadSpeed = 5200.0;
constexpr double MinimumOncomingSpeed = 350.0;
constexpr double MinimumRivalApproachSpeed = 310.0;
constexpr double MaximumOpposingSideSpeed = 550.0;
constexpr double MaxInitialBodyForecastSeconds = 0.22;
constexpr double MaxLateralPlanSpeed = 560.0;
constexpr double MinimumShiftSeconds = 0.20;
constexpr double MinimumLookAheadCm = 680.0;
constexpr double MaximumLookAheadCm = 1130.0;
constexpr double ManeuverPaddingCm = 42.0;
constexpr double RoadSweepPaddingCm = 14.0;

double Dot(CircuitPoint point, CircuitPoint axis) noexcept
{
    return point.X * axis.X + point.Y * axis.Y;
}

CircuitPoint Delta(CircuitPoint a, CircuitPoint b) noexcept
{
    return {a.X - b.X, a.Y - b.Y};
}

CircuitPoint At(CircuitPoint start, CircuitPoint v, double time) noexcept
{
    return {start.X + v.X * time, start.Y + v.Y * time};
}

bool BoundVelocity(CircuitPoint v) noexcept
{
    return std::hypot(v.X, v.Y) <= MaxRoadSpeed;
}

bool SupportedPair(const FleetIncomingStraight& road, const RivalLocalHeadwaySample& s) noexcept
{
    if (!IsCircuitGate(s.NextGate) || !s.Qualified || s.Passing || !s.ActorKey ||
        road.LengthCm < MinimumRoadLengthCm || !BoundVelocity(s.RivalVelocity) ||
        !BoundVelocity(s.LeaderVelocity) || !FleetLanePoseFitsSlab(s.Rival, road.Slab) ||
        !FleetLanePoseFitsSlab(s.Leader, road.Slab))
        return false;
    const double ego = FleetLaneAlong(road, s.Rival.Position);
    const double player = FleetLaneAlong(road, s.Leader.Position);
    const double egoYaw = std::abs(std::remainder(s.Rival.HeadingDegrees - road.Heading, 360.0));
    // Heading is a chassis orientation, not proof of travel direction.
    // A player backing toward us also needs real opposing velocity.
    const double playerYaw = std::abs(std::remainder(s.Leader.HeadingDegrees - road.Heading, 180.0));
    return ego >= -road.LengthCm + RoadEntryInsetCm && ego <= -CornerRunwayCm &&
        player >= -road.LengthCm - 120.0 && player <= 360.0 &&
        egoYaw <= MaxRivalYaw && playerYaw <= MaxPlayerYaw;
}

struct Chunk final
{
    CircuitPose Start{};
    CircuitPose End{};
    double Begins = 0.0;
    double Duration = 0.0;
};

bool TouchesBarrier(const Chunk& segment, double boxX, double boxY) noexcept
{
    const auto motion = Delta(segment.End.Position, segment.Start.Position);
    for (int i = 0; i < CircuitCollisionBlockCount; ++i)
    {
        const auto block = PlannedCollisionBlock(i);
        if (!IsValidCollisionBlock(block)) return true;
        if (block.Style != CollisionBlockStyle::Barrier) continue;
        const auto overlapX = SolveFootprintAxisWindow(segment.Start.Position.X - block.Center.X,
            motion.X, block.ScaleX * 50.0 + boxX, 1.0);
        const auto overlapY = SolveFootprintAxisWindow(segment.Start.Position.Y - block.Center.Y,
            motion.Y, block.ScaleY * 50.0 + boxY, 1.0);
        if (!overlapX.Valid || !overlapY.Valid ||
            (overlapX.Intersects && overlapY.Intersects &&
             std::max(overlapX.EntrySeconds, overlapY.EntrySeconds) <=
             std::min(overlapX.ExitSeconds, overlapY.ExitSeconds)))
            return true;
    }
    return false;
}

bool FitsPaddedRoad(const Chunk& chunk, const FleetIncomingStraight& road,
    double& extentX, double& extentY) noexcept
{
    if (!FleetLanePoseFitsSlab(chunk.Start, road.Slab) ||
        !FleetLanePoseFitsSlab(chunk.End, road.Slab))
        return false;

    const auto slab = PlannedCollisionBlock(road.Slab);
    if (!IsValidCollisionBlock(slab) || slab.Style != CollisionBlockStyle::Asphalt)
        return false;
    const auto a = MakeStartGridRect(chunk.Start);
    const auto b = MakeStartGridRect(chunk.End);
    // Layout footprint plus bounded angular sweep allowance. Endpoints
    // and their translation lie inside one convex authored slab.
    const double headingChange = std::abs(std::remainder(
        chunk.End.HeadingDegrees - chunk.Start.HeadingDegrees, 360.0));
    if (headingChange > 38.0) return false;
    const double angularPad = 0.5 * std::hypot(a.HalfLength, a.HalfWidth) *
        headingChange * std::numbers::pi / 180.0 + RoadSweepPaddingCm;
    extentX = std::max(StartGridProjectionRadius(a, 1.0, 0.0),
        StartGridProjectionRadius(b, 1.0, 0.0)) + angularPad;
    extentY = std::max(StartGridProjectionRadius(a, 0.0, 1.0),
        StartGridProjectionRadius(b, 0.0, 1.0)) + angularPad;
    for (const auto point : {chunk.Start.Position, chunk.End.Position})
    {
        if (std::abs(point.X - slab.Center.X) + extentX > slab.ScaleX * 50.0 ||
            std::abs(point.Y - slab.Center.Y) + extentY > slab.ScaleY * 50.0)
            return false;
    }
    return true;
}

bool SweptPlayer(const Chunk& segment, const RivalLocalHeadwaySample& s) noexcept
{
    if (segment.Duration <= 0.0) return true;
    const auto distance = Delta(segment.End.Position, segment.Start.Position);
    const CircuitPose opponent{At(s.Leader.Position, s.LeaderVelocity, segment.Begins),
                               s.Leader.HeadingDegrees};
    const auto bounds = MakeStartGridRect(segment.Start);
    const double headingChange = std::abs(std::remainder(
        segment.End.HeadingDegrees - segment.Start.HeadingDegrees, 360.0));
    const double yawPad = std::hypot(bounds.HalfLength, bounds.HalfWidth) *
        headingChange * std::numbers::pi / 180.0;
    const auto overlap = SweepPlanarFootprints({segment.Start, opponent,
        s.LeaderVelocity.X - distance.X / segment.Duration,
        s.LeaderVelocity.Y - distance.Y / segment.Duration,
        segment.Duration, ManeuverPaddingCm + yawPad});
    return !overlap.Valid || overlap.Intersects;
}

double DeclaredLateralMargin(const FleetIncomingStraight& road, const RivalLocalHeadwaySample& s,
    double side, double time) noexcept
{
    const auto player = At(s.Leader.Position, s.LeaderVelocity, time);
    return std::abs(FleetLaneLateral(road, player) - side);
}
} // namespace

OncomingRoadPair DescribeOncomingRoadPair(const RivalLocalHeadwaySample& s) noexcept
{
    const auto road = DescribeFleetIncomingStraight(s.NextGate);
    if (!SupportedPair(road, s)) return {};

    const double rivalAlong = FleetLaneAlong(road, s.Rival.Position);
    const double playerAlong = FleetLaneAlong(road, s.Leader.Position);
    const double playerForward = Dot(s.LeaderVelocity, road.Forward);
    const double rivalForward = Dot(s.RivalVelocity, road.Forward);
    const bool opposing = playerForward <= -MinimumOncomingSpeed &&
        rivalForward >= MinimumRivalApproachSpeed &&
        std::abs(Dot(s.LeaderVelocity, road.Right)) <= MaximumOpposingSideSpeed;
    const auto relative = Delta(s.LeaderVelocity, s.RivalVelocity);
    const auto projected = SweepPlanarFootprints({s.Rival, s.Leader, relative.X, relative.Y,
        OncomingFullLookaheadSeconds, ManeuverPaddingCm});
    if (!projected.Valid) return {};
    return {true, opposing, projected.Intersects, rivalAlong,
        FleetLaneLateral(road, s.Rival.Position), playerAlong - rivalAlong,
        FleetLaneLateral(road, s.Leader.Position), playerForward - rivalForward,
        projected.Intersects ? projected.EntrySeconds : 0.0};
}

OncomingCorridorCandidate ScreenOncomingCorridor(const RivalLocalHeadwaySample& s,
    double laneCm) noexcept
{
    const auto road = DescribeFleetIncomingStraight(s.NextGate);
    if (!SupportedPair(road, s) || !std::isfinite(laneCm) ||
        std::abs(laneCm) > OncomingLaneOffsetCm + 1.0)
        return {};

    const double forward = Dot(s.RivalVelocity, road.Forward);
    if (forward < -50.0) return {};
    const double selfAlong = FleetLaneAlong(road, s.Rival.Position);
    const double selfLane = FleetLaneLateral(road, s.Rival.Position);
    // This is advisory path geometry, not a projection of invented torque.
    // At very low speed probe a bounded short roll without planning a stop.
    const double planned = std::max(280.0, forward);
    const double shiftSeconds = std::clamp(
        std::abs(laneCm - selfLane) / MaxLateralPlanSpeed, MinimumShiftSeconds, 1.25);
    const double finalAlong = selfAlong + planned * OncomingFullLookaheadSeconds;
    if (finalAlong >= -CornerRunwayCm * 0.5)
        return {OncomingCorridorStatus::OutsideRoad};
    const CircuitPose midpoint{FleetLaneWorld(road, selfAlong + planned * shiftSeconds, laneCm),
                               road.Heading};
    const CircuitPose end{FleetLaneWorld(road, finalAlong, laneCm), road.Heading};
    const Chunk shift{s.Rival, midpoint, 0.0, shiftSeconds};
    const Chunk hold{midpoint, end, shiftSeconds, OncomingFullLookaheadSeconds - shiftSeconds};

    for (const auto& chord : {shift, hold})
    {
        double boxX = 0.0, boxY = 0.0;
        if (!FitsPaddedRoad(chord, road, boxX, boxY))
            return {OncomingCorridorStatus::OutsideRoad};
        if (TouchesBarrier(chord, boxX, boxY))
            return {OncomingCorridorStatus::Barrier};
        if (SweptPlayer(chord, s))
            return {OncomingCorridorStatus::ProjectedActorContact};
    }

    const auto relative = Delta(s.LeaderVelocity, s.RivalVelocity);
    const auto immediate = SweepPlanarFootprints({s.Rival, s.Leader, relative.X, relative.Y,
        MaxInitialBodyForecastSeconds, ManeuverPaddingCm});
    if (!immediate.Valid || immediate.Intersects)
        return {OncomingCorridorStatus::ProjectedActorContact};

    const auto aim = FleetLaneWorld(road,
        selfAlong + std::clamp(planned * 0.72, MinimumLookAheadCm, MaximumLookAheadCm), laneCm);
    if (!FleetLanePoseFitsSlab({aim, road.Heading}, road.Slab))
        return {OncomingCorridorStatus::OutsideRoad};
    const double margin = DeclaredLateralMargin(road, s, laneCm, shiftSeconds);
    return {OncomingCorridorStatus::Clear, aim, laneCm, margin};
}

OncomingCorridorCandidate ChooseOncomingCorridor(const RivalLocalHeadwaySample& s,
    const OncomingRoadPair& pair) noexcept
{
    if (!pair.Available || !pair.Opposing || !pair.PredictedConflict)
        return {};
    const auto negative = ScreenOncomingCorridor(s, -OncomingLaneOffsetCm);
    const auto positive = ScreenOncomingCorridor(s, OncomingLaneOffsetCm);
    if (!negative.Available()) return positive;
    if (!positive.Available()) return negative;

    // Use actual clearance then smaller lateral movement. The remaining
    // symmetric tie has a stable road-relative side, never per-tick noise.
    const double negativeScore = negative.ForecastMarginCm - 0.25 * std::abs(pair.RivalLaneCm - negative.LaneCm);
    const double positiveScore = positive.ForecastMarginCm - 0.25 * std::abs(pair.RivalLaneCm - positive.LaneCm);
    return negativeScore > positiveScore + 1.0 ? negative : positive;
}
} // namespace latebrake
