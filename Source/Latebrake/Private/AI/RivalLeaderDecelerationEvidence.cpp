#include "AI/RivalLeaderDecelerationEvidence.h"

#include "AI/FleetLineAim.h"
#include "AI/FleetPassingLane.h"
#include "AI/RivalRouteProgress.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
using State = LeaderDecelerationState;
constexpr double MinimumSelfSpeedCmS = 390.0;
constexpr double MinimumLeaderSpeedCmS = 365.0;
constexpr double MaximumVelocityCmS = 8500.0;
constexpr double HeadwayEntryInsetCm = 160.0;
constexpr double MinAheadBeforeGateCm = 460.0;
constexpr double MinGeometryBumperGapCm = 205.0;
constexpr double MaxGeometryBumperGapCm = 3900.0;
constexpr double MaxHeadingDegrees = 23.0;
constexpr double MaximumSideSpeedCmS = 340.0;
constexpr double DiscernibleDropCmS2 = 530.0;
constexpr double MaximumPlausibleDecelCmS2 = 3250.0;
constexpr double MaxRateSpread = 2.25;
constexpr double MinTotalDropCmS = 68.0;
constexpr double EvidenceWindowMaxSeconds = 0.45;
constexpr double ResidualLimitCm = 85.0;
constexpr double LanePaddingCm = 30.0;
constexpr double LaneConfirmProjectionSeconds = 0.44;

double Dot(CircuitPoint a, CircuitPoint b) noexcept
{
    return a.X * b.X + a.Y * b.Y;
}

bool FitsAlignedBody(const FleetIncomingStraight& road, CircuitPose pose,
    CircuitPoint velocity) noexcept
{
    return std::hypot(velocity.X, velocity.Y) <= MaximumVelocityCmS &&
        std::abs(std::remainder(pose.HeadingDegrees - road.Heading, 360.0)) <= MaxHeadingDegrees &&
        std::abs(Dot(velocity, road.Right)) <= MaximumSideSpeedCmS &&
        FleetLanePoseFitsSlab(pose, road.Slab);
}

bool MotionMatches(CircuitPoint before, CircuitPoint after, CircuitPoint initial,
                   CircuitPoint final, double dt) noexcept
{
    return std::hypot(after.X - before.X - (initial.X + final.X) * 0.5 * dt,
                      after.Y - before.Y - (initial.Y + final.Y) * 0.5 * dt)
        <= ResidualLimitCm;
}

RivalLeaderDeceleration LookAtSameLeader(const RivalLeaderDecelerationSample& input) noexcept
{
    const auto& s = input.Motion;
    if (!input.PhysicallyObservedPair || input.HigherPriority ||
        !s.Qualified || s.Passing || !IsCircuitGate(s.NextGate) || !s.ActorKey ||
        !RivalRouteProgress::HasQualifiedFrameTime(s.FrameSeconds))
        return {};

    const auto road = DescribeFleetIncomingStraight(s.NextGate);
    if (!FitsAlignedBody(road, s.Rival, s.RivalVelocity) ||
        !FitsAlignedBody(road, s.Leader, s.LeaderVelocity))
        return {};

    const double rivalAlong = FleetLaneAlong(road, s.Rival.Position);
    const double leaderAlong = FleetLaneAlong(road, s.Leader.Position);
    const double rivalSpeed = Dot(s.RivalVelocity, road.Forward);
    const double leaderSpeed = Dot(s.LeaderVelocity, road.Forward);
    if (rivalAlong < -road.LengthCm + HeadwayEntryInsetCm ||
        leaderAlong > -MinAheadBeforeGateCm ||
        rivalSpeed < MinimumSelfSpeedCmS || leaderSpeed < MinimumLeaderSpeedCmS)
        return {};

    const auto a = MakeStartGridRect(s.Rival);
    const auto b = MakeStartGridRect(s.Leader);
    const double totalLength = StartGridProjectionRadius(a, road.Forward.X, road.Forward.Y) +
        StartGridProjectionRadius(b, road.Forward.X, road.Forward.Y);
    const double totalWidth = StartGridProjectionRadius(a, road.Right.X, road.Right.Y) +
        StartGridProjectionRadius(b, road.Right.X, road.Right.Y) + LanePaddingCm;
    const double gap = leaderAlong - rivalAlong - totalLength;
    if (gap < MinGeometryBumperGapCm || gap > MaxGeometryBumperGapCm)
        return {};

    const double side = FleetLaneLateral(road, s.Leader.Position) - FleetLaneLateral(road, s.Rival.Position);
    const double lateralVelocity = Dot(s.LeaderVelocity, road.Right) - Dot(s.RivalVelocity, road.Right);
    double first = 0.0, last = LaneConfirmProjectionSeconds;
    if (!ClipFleetPassAxis(side, lateralVelocity, totalWidth, first, last) ||
        first > 0.0 || last < LaneConfirmProjectionSeconds - 1.0e-8)
        return {}; // A genuine lane departure or crossing belongs to other policies.

    return {State::SteadyLeader, gap, rivalSpeed, leaderSpeed, 0.0, 0.0};
}
} // namespace

void RivalLeaderDecelerationEvidence::ClearDrop() noexcept
{
    DropWindowSeconds = DropCmS = MinimumDropRate = MaxDropRate = 0.0;
    ConsistentFrames = 0;
    Oldest = 0;
}

void RivalLeaderDecelerationEvidence::AddDrop(double seconds, double delta, double rate) noexcept
{
    const auto capacity = static_cast<unsigned>(DropHistory.size());
    while (ConsistentFrames &&
        (ConsistentFrames == capacity || DropWindowSeconds + seconds > EvidenceWindowMaxSeconds))
    {
        DropWindowSeconds -= DropHistory[Oldest].Seconds;
        DropCmS -= DropHistory[Oldest].Delta;
        Oldest = (Oldest + 1) % capacity;
        --ConsistentFrames;
    }
    DropHistory[(Oldest + ConsistentFrames) % capacity] = {seconds, delta, rate};
    ++ConsistentFrames;
    DropWindowSeconds += seconds;
    DropCmS += delta;

    MinimumDropRate = MaxDropRate = rate;
    for (unsigned i = 0; i < ConsistentFrames; ++i)
    {
        const double entry = DropHistory[(Oldest + i) % capacity].Rate;
        MinimumDropRate = std::min(MinimumDropRate, entry);
        MaxDropRate = std::max(MaxDropRate, entry);
    }
}

void RivalLeaderDecelerationEvidence::Reset() noexcept
{
    Previous = {};
    HasMotion = false;
    PriorLeaderSpeed = 0.0;
    ClearDrop();
}

bool RivalLeaderDecelerationEvidence::SameMotionEpoch(const RivalLeaderDecelerationSample& s) const noexcept
{
    return Previous.Motion.NextGate == s.Motion.NextGate &&
        Previous.Motion.ActorKey == s.Motion.ActorKey &&
        Previous.LeaderPlacement == s.LeaderPlacement && Previous.RivalPlacement == s.RivalPlacement;
}

RivalLeaderDeceleration RivalLeaderDecelerationEvidence::Observe(
    const RivalLeaderDecelerationSample& input) noexcept
{
    const auto& s = input.Motion;
    if (!s.Simulation)
    {
        Reset();
        return {State::Legacy};
    }
    if (!input.WorldFrame || input.WorldFrame <= Previous.WorldFrame)
    {
        HasMotion = false;
        ClearDrop();
        return {};
    }

    const double oldSpeed = PriorLeaderSpeed;
    const bool continuous = HasMotion && SameMotionEpoch(input) &&
        input.WorldFrame - Previous.WorldFrame == 1 &&
        MotionMatches(Previous.Motion.Rival.Position, s.Rival.Position,
                     Previous.Motion.RivalVelocity, s.RivalVelocity, s.FrameSeconds) &&
        MotionMatches(Previous.Motion.Leader.Position, s.Leader.Position,
                     Previous.Motion.LeaderVelocity, s.LeaderVelocity, s.FrameSeconds);
    auto measured = LookAtSameLeader(input);
    Previous = input;
    HasMotion = measured.HasQualifiedLane();
    PriorLeaderSpeed = measured.LeaderForwardCmS;
    if (!HasMotion)
    {
        ClearDrop();
        return measured;
    }
    if (!continuous)
    {
        ClearDrop();
        measured.State = State::Baseline;
        return measured;
    }

    const double delta = oldSpeed - measured.LeaderForwardCmS;
    const double rate = delta / s.FrameSeconds;
    if (!std::isfinite(rate) || rate > MaximumPlausibleDecelCmS2)
    {
        // A discontinuous one-frame step cannot predict a braking wave.
        ClearDrop();
        measured.State = State::Baseline;
        return measured;
    }
    if (rate < DiscernibleDropCmS2)
    {
        ClearDrop();
        return measured;
    }

    const bool startNew = !ConsistentFrames || rate < MaxDropRate / MaxRateSpread ||
        rate > MinimumDropRate * MaxRateSpread;
    if (startNew)
        ClearDrop();
    AddDrop(s.FrameSeconds, delta, rate);
    measured.ObservedSeconds = DropWindowSeconds;
    if (ConsistentFrames < MinimumEvidenceFrames || DropWindowSeconds < MinimumEvidenceSeconds ||
        DropCmS < MinTotalDropCmS)
    {
        measured.State = State::Forming;
        return measured;
    }

    // Limit forward extrapolation to the slowest sustained observed drop;
    // a high individual derivative never drives the cap alone.
    measured.State = State::Confirmed;
    measured.MeasuredDecelerationCmS2 = std::min(MinimumDropRate, DropCmS / DropWindowSeconds);
    return measured;
}
} // namespace latebrake
