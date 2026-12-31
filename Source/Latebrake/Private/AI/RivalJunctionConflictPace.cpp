#include "AI/RivalJunctionConflictPace.h"

#include "AI/FleetLineAim.h"
#include "AI/RivalRouteProgress.h"
#include "Track/PlanarFootprintSweep.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
using Phase = JunctionConflictPhase;
constexpr double PaddedContactCm = 45.0;
constexpr double MinimumBranchProgressCm = 135.0;
constexpr double MaximumBranchDistanceCm = 2350.0;
constexpr double MaximumApproachDistanceCm = 2700.0;
constexpr double MinimumApproachDistanceCm = 130.0;
constexpr double MaximumPlanarSpeed = 5500.0;
constexpr double MaxApproachHeadingError = 26.0;
constexpr double MaxLateralSpeed = 260.0;
constexpr double MinRivalApproachSpeed = 380.0;
constexpr double MinReturnSpeed = 300.0;
constexpr double PoseResidualLimitCm = 75.0;
constexpr double YieldReserveCm = 145.0;

struct Rectangle final
{
    double MinX = 0.0;
    double MaxX = 0.0;
    double MinY = 0.0;
    double MaxY = 0.0;

    bool Valid() const noexcept { return MinX < MaxX && MinY < MaxY; }
};

struct Conflict final
{
    bool Available = false;
    bool Predicted = false;
    double At = 0.0;
    double RequestedCeiling = 1.0;
    bool AcquireAllowed = false;
};

double Dot(CircuitPoint a, CircuitPoint b) noexcept
{
    return a.X * b.X + a.Y * b.Y;
}

bool ValidMotion(CircuitPoint v) noexcept
{
    return std::isfinite(v.X) && std::isfinite(v.Y) &&
        std::hypot(v.X, v.Y) <= MaximumPlanarSpeed;
}

bool Continuous(CircuitPoint oldPose, CircuitPoint newPose, CircuitPoint oldVelocity,
    CircuitPoint newVelocity, double dt) noexcept
{
    return std::hypot(newPose.X - oldPose.X - (oldVelocity.X + newVelocity.X) * dt * 0.5,
                      newPose.Y - oldPose.Y - (oldVelocity.Y + newVelocity.Y) * dt * 0.5)
        <= PoseResidualLimitCm;
}

Rectangle AsphaltBounds(const FleetIncomingStraight& road) noexcept
{
    if (road.Slab < 0 || road.Slab >= CircuitCollisionBlockCount)
        return {};
    const auto block = PlannedCollisionBlock(road.Slab);
    if (!IsValidCollisionBlock(block) || block.Style != CollisionBlockStyle::Asphalt)
        return {};
    return {block.Center.X - block.ScaleX * 50.0, block.Center.X + block.ScaleX * 50.0,
            block.Center.Y - block.ScaleY * 50.0, block.Center.Y + block.ScaleY * 50.0};
}

Rectangle SharedAsphalt(const FleetIncomingStraight& incoming,
                        const FleetIncomingStraight& outgoing) noexcept
{
    const auto a = AsphaltBounds(incoming);
    const auto b = AsphaltBounds(outgoing);
    if (!a.Valid() || !b.Valid()) return {};
    return {std::max(a.MinX, b.MinX), std::min(a.MaxX, b.MaxX),
            std::max(a.MinY, b.MinY), std::min(a.MaxY, b.MaxY)};
}

struct RegionWindow final
{
    bool Intersects = false;
    double Start = 0.0;
    double End = 0.0;
};

// The real shared region must be reachable by BOTH padded bodies during
// the actual same interval, not merely by two independently crossing lines.
RegionWindow BodyVisits(Rectangle region, CircuitPose pose, CircuitPoint v) noexcept
{
    const auto bounds = MakeStartGridRect(pose);
    const double middleX = (region.MinX + region.MaxX) * 0.5;
    const double middleY = (region.MinY + region.MaxY) * 0.5;
    const double paddingX = StartGridProjectionRadius(bounds, 1.0, 0.0);
    const double paddingY = StartGridProjectionRadius(bounds, 0.0, 1.0);
    const auto x = SolveFootprintAxisWindow(pose.Position.X - middleX, v.X,
        region.MaxX - middleX + paddingX, RivalJunctionConflictPace::ForecastSeconds);
    const auto y = SolveFootprintAxisWindow(pose.Position.Y - middleY, v.Y,
        region.MaxY - middleY + paddingY, RivalJunctionConflictPace::ForecastSeconds);
    if (!x.Valid || !y.Valid || !x.Intersects || !y.Intersects) return {};
    const double begin = std::max(x.EntrySeconds, y.EntrySeconds);
    const double end = std::min(x.ExitSeconds, y.ExitSeconds);
    return {begin <= end, begin, end};
}

double SpaceBeforeOverlap(Rectangle region, const FleetIncomingStraight& entrance,
                          CircuitPose pose) noexcept
{
    const auto axis = entrance.Forward;
    const CircuitPoint near{
        axis.X >= 0.0 ? region.MinX : region.MaxX,
        axis.Y >= 0.0 ? region.MinY : region.MaxY
    };
    const auto bounds = MakeStartGridRect(pose);
    const double radius = StartGridProjectionRadius(bounds, axis.X, axis.Y);
    return std::max(0.0, Dot(near, axis) - Dot(pose.Position, axis) - radius);
}

Conflict Evaluate(const RivalJunctionConflictSample& input) noexcept
{
    const auto& s = input.Motion;
    if (!s.Qualified || !input.QualifiedPhysicalPair || input.HigherPriorityManeuver ||
        s.Passing || !s.ActorKey || !IsCircuitGate(s.NextGate) ||
        !RivalRouteProgress::HasQualifiedFrameTime(s.FrameSeconds) ||
        !ValidMotion(s.RivalVelocity) || !ValidMotion(s.LeaderVelocity) ||
        !std::isfinite(s.SafeDeceleration) ||
        s.SafeDeceleration < 1.0 || s.SafeDeceleration > 3000.0)
        return {};

    const auto entrance = DescribeFleetIncomingStraight(s.NextGate);
    const auto branch = DescribeFleetIncomingStraight((s.NextGate + 1) % CircuitGateCount);
    const auto pivot = entrance.Gate;
    const auto region = SharedAsphalt(entrance, branch);
    if (!region.Valid() || std::abs(Dot(entrance.Forward, branch.Forward)) > 0.01 ||
        !FleetLanePoseFitsSlab(s.Rival, entrance.Slab) ||
        !IsValidStartGridPose(s.Leader))
        return {};

    const double rivalPace = Dot(s.RivalVelocity, entrance.Forward);
    const double rivalBefore = -FleetLaneAlong(entrance, s.Rival.Position);
    if (rivalBefore < MinimumApproachDistanceCm || rivalBefore > MaximumApproachDistanceCm ||
        rivalPace < MinRivalApproachSpeed ||
        std::abs(Dot(s.RivalVelocity, entrance.Right)) > MaxLateralSpeed ||
        std::abs(std::remainder(s.Rival.HeadingDegrees - entrance.Heading, 360.0))
            > MaxApproachHeadingError)
        return {};

    if (!FleetLanePoseFitsSlab(s.Leader, branch.Slab))
    {
        // A real player outside both authored approaches is unsupported,
        // not evidence for a graduated handback or a newly clear path.
        return FleetLanePoseFitsSlab(s.Leader, entrance.Slab)
            ? Conflict{true, false, 0.0, 1.0} : Conflict{};
    }

    const auto relative = CircuitPoint{s.Leader.Position.X - pivot.X,
                                       s.Leader.Position.Y - pivot.Y};
    const double playerBeyondGate = Dot(relative, branch.Forward);
    const double playerBranchPace = Dot(s.LeaderVelocity, branch.Forward);
    const double playerAcrossPace = Dot(s.LeaderVelocity, branch.Right);
    if (playerBeyondGate < MinimumBranchProgressCm ||
        playerBeyondGate > MaximumBranchDistanceCm ||
        std::abs(playerAcrossPace) > MaxLateralSpeed ||
        std::abs(std::remainder(s.Leader.HeadingDegrees - branch.Heading, 180.0))
            > MaxApproachHeadingError)
        return {true, false, 0.0, 1.0};

    const auto self = BodyVisits(region, s.Rival, s.RivalVelocity);
    const auto other = BodyVisits(region, s.Leader, s.LeaderVelocity);
    const auto swept = SweepPlanarFootprints({s.Rival, s.Leader,
        s.LeaderVelocity.X - s.RivalVelocity.X,
        s.LeaderVelocity.Y - s.RivalVelocity.Y,
        RivalJunctionConflictPace::ForecastSeconds, PaddedContactCm});
    if (!swept.Valid) return {};
    if (!self.Intersects || !other.Intersects || !swept.Intersects)
        return {true, false, 0.0, 1.0};
    const double soon = std::max({self.Start, other.Start, swept.EntrySeconds});
    const double until = std::min({self.End, other.End, swept.ExitSeconds});
    if (soon > until) return {true, false, 0.0, 1.0};

    // Measured brake capability is only an advisory pace scale. The policy
    // removes propulsion, not brakes, and never promises stopping distance.
    const double runway = SpaceBeforeOverlap(region, entrance, s.Rival);
    const double softDeceleration = std::min(600.0, s.SafeDeceleration * 0.4);
    const double softPace = std::sqrt(2.0 * softDeceleration *
        std::max(0.0, runway - YieldReserveCm));
    const double demand = std::clamp((softPace - rivalPace) / 900.0 + 0.35, 0.06, 0.58);
    const double urgency = std::clamp(soon / RivalJunctionConflictPace::ForecastSeconds,
                                     0.18, 1.0);
    return {true, true, soon, std::min(demand, 0.60 * urgency),
            playerBranchPace <= -MinReturnSpeed};
}

RivalJunctionConflictDecision Output(PilotCommand command, Phase phase,
    double when = 0.0, double cap = 1.0) noexcept
{
    if (!command.Brake && !command.Arrived && std::isfinite(command.Throttle) &&
        command.Throttle >= 0.0 && command.Throttle <= 1.0 && cap < 1.0)
        command.Throttle = std::min(cap, command.Throttle);
    return {command, phase, when, cap};
}
} // namespace

void RivalJunctionConflictPace::DiscardEvidence() noexcept
{
    HasBaseline = HasYielded = false;
    SeenConflict = SeenClear = 0.0;
    Ceiling = 1.0;
}

void RivalJunctionConflictPace::Reset() noexcept
{
    Gate = -1;
    Actor = Placement = Sequence = 0;
    LastRival = LastPlayer = LastRivalVelocity = LastPlayerVelocity = {};
    DiscardEvidence();
}

RivalJunctionConflictDecision RivalJunctionConflictPace::Apply(
    PilotCommand command, const RivalJunctionConflictSample& input) noexcept
{
    const auto& s = input.Motion;
    if (!s.Simulation)
    {
        Reset();
        return Output(command, Phase::Legacy);
    }
    if (Gate != s.NextGate || Actor != s.ActorKey || Placement != input.PlayerPlacement)
    {
        Reset();
        Gate = s.NextGate;
        Actor = s.ActorKey;
        Placement = input.PlayerPlacement;
    }
    if (!s.Sequence || s.Sequence <= Sequence)
    {
        DiscardEvidence(); // Never lower the same-scope sequence watermark.
        return Output(command, Phase::Unavailable);
    }
    const bool adjacent = Sequence != 0 && s.Sequence - Sequence == 1;
    Sequence = s.Sequence;
    const auto conflict = Evaluate(input);
    if (!conflict.Available)
    {
        DiscardEvidence();
        return Output(command, Phase::Unavailable);
    }

    const bool coherent = adjacent && HasBaseline &&
        Continuous(LastRival, s.Rival.Position, LastRivalVelocity,
            s.RivalVelocity, s.FrameSeconds) &&
        Continuous(LastPlayer, s.Leader.Position, LastPlayerVelocity,
            s.LeaderVelocity, s.FrameSeconds);
    if (!coherent)
        DiscardEvidence();
    HasBaseline = true;
    LastRival = s.Rival.Position;
    LastPlayer = s.Leader.Position;
    LastRivalVelocity = s.RivalVelocity;
    LastPlayerVelocity = s.LeaderVelocity;
    if (!coherent)
        return Output(command, Phase::Observing);

    if (conflict.Predicted)
    {
        SeenClear = 0.0;
        // Stationary or departing traffic cannot initiate this specific
        // returning-branch policy, but a car that actually still occupies
        // the projected overlap is not proof that an old conflict cleared.
        if (!HasYielded && !conflict.AcquireAllowed)
        {
            SeenConflict = 0.0;
            return Output(command, Phase::Clear);
        }
        SeenConflict = std::min(EntrySeconds, SeenConflict + s.FrameSeconds);
        if (!HasYielded && SeenConflict < EntrySeconds)
            return Output(command, Phase::Observing, conflict.At);
        HasYielded = true;
        Ceiling = std::min(Ceiling, conflict.RequestedCeiling);
        return Output(command, Phase::SoftYield, conflict.At, Ceiling);
    }

    SeenConflict = 0.0;
    if (!HasYielded)
        return Output(command, Phase::Clear);
    SeenClear = std::min(ClearSeconds, SeenClear + s.FrameSeconds);
    if (SeenClear < ClearSeconds)
        return Output(command, Phase::ClearDwell, 0.0, Ceiling);
    Ceiling = std::min(1.0, Ceiling + ReleasePerSecond * s.FrameSeconds);
    if (Ceiling < 1.0)
        return Output(command, Phase::Handback, 0.0, Ceiling);
    HasYielded = false;
    return Output(command, Phase::Clear);
}
} // namespace latebrake
