#include "AI/RivalObstructionHistory.h"

#include "AI/FleetLineAim.h"
#include "AI/FleetPassingLane.h"
#include "AI/RivalRouteProgress.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
enum class Contact { Unsupported, Occupied, Clear, Ambiguous };
constexpr double MaxPoseJumpCm = 120.0;
constexpr double MaxHeadingDegrees = 24.0;
constexpr double MinimumCornerRunwayCm = 700.0;
constexpr double MinimumRivalRoadEntryCm = 160.0;
constexpr double ProjectionSeconds = 0.55;
constexpr double MaximumLeadBlockSpeedCmS = 430.0;
constexpr double MaximumQueuedRivalSpeedCmS = 720.0;
constexpr double ForwardReliefSpeedCmS = 180.0;
constexpr double ReliefFrontSpeedCmS = 650.0;
constexpr double MaximumBlockBumperGapCm = 1280.0;
constexpr double MaximumAmbiguousSeconds = 0.28;
constexpr double EpisodeLookbackSeconds = 2.40;
constexpr double WidthAllowanceCm = 45.0;
constexpr double InitialRecoveryCap = 0.28;

double Project(CircuitPoint p, CircuitPoint axis) noexcept
{
    return p.X * axis.X + p.Y * axis.Y;
}

bool ValidVelocity(CircuitPoint v) noexcept
{
    return std::isfinite(v.X) && std::isfinite(v.Y) &&
        std::hypot(v.X, v.Y) <= 10000.0;
}

bool MotionCoherent(CircuitPoint from, CircuitPoint to, CircuitPoint priorVelocity,
                    CircuitPoint currentVelocity, double seconds) noexcept
{
    const double x = to.X - from.X - (priorVelocity.X + currentVelocity.X) * 0.5 * seconds;
    const double y = to.Y - from.Y - (priorVelocity.Y + currentVelocity.Y) * 0.5 * seconds;
    return std::hypot(x, y) <= MaxPoseJumpCm;
}

bool BodyFits(const FleetIncomingStraight& road, CircuitPose pose) noexcept
{
    return std::abs(std::remainder(pose.HeadingDegrees - road.Heading, 360.0))
               <= MaxHeadingDegrees &&
        FleetLanePoseFitsSlab(pose, road.Slab);
}

Contact Classify(const RivalObstructionSample& input) noexcept
{
    const auto& s = input.Motion;
    if (!s.Qualified || !input.FreshEligibleTraffic || s.Passing ||
        !IsCircuitGate(s.NextGate) || s.ActorKey == 0 ||
        !RivalRouteProgress::HasQualifiedFrameTime(s.FrameSeconds) ||
        !ValidVelocity(s.RivalVelocity) || !ValidVelocity(s.LeaderVelocity))
        return Contact::Unsupported;

    const auto road = DescribeFleetIncomingStraight(s.NextGate);
    if (!BodyFits(road, s.Rival) || !BodyFits(road, s.Leader))
        return Contact::Unsupported;
    const double rivalAlong = FleetLaneAlong(road, s.Rival.Position);
    const double leaderAlong = FleetLaneAlong(road, s.Leader.Position);
    if (rivalAlong < -road.LengthCm + MinimumRivalRoadEntryCm ||
        rivalAlong > -MinimumCornerRunwayCm ||
        leaderAlong < -road.LengthCm || leaderAlong > 0.0)
        return Contact::Unsupported;

    const double playerPace = Project(s.LeaderVelocity, road.Forward);
    const double rivalPace = Project(s.RivalVelocity, road.Forward);
    if (rivalPace < 0.0 || playerPace < 0.0)
        return Contact::Unsupported;

    const auto rivalBox = MakeStartGridRect(s.Rival);
    const auto leaderBox = MakeStartGridRect(s.Leader);
    const double totalLength =
        StartGridProjectionRadius(rivalBox, road.Forward.X, road.Forward.Y) +
        StartGridProjectionRadius(leaderBox, road.Forward.X, road.Forward.Y);
    const double totalWidth =
        StartGridProjectionRadius(rivalBox, road.Right.X, road.Right.Y) +
        StartGridProjectionRadius(leaderBox, road.Right.X, road.Right.Y) + WidthAllowanceCm;
    const double relativeSide = FleetLaneLateral(road, s.Leader.Position) -
        FleetLaneLateral(road, s.Rival.Position);
    const double lateralVelocity = Project(s.LeaderVelocity, road.Right) -
        Project(s.RivalVelocity, road.Right);
    const double relativeAlong = leaderAlong - rivalAlong;
    const double relativeForward = playerPace - rivalPace;
    const double projected = relativeAlong + relativeForward * ProjectionSeconds;
    double first = 0.0, last = ProjectionSeconds;
    const bool entersLane = ClipFleetPassAxis(relativeSide, lateralVelocity,
        totalWidth, first, last);

    // The same time slice must have a relevant forward car and lane overlap;
    // a later lateral crossing after the car has passed is not evidence.
    if (!entersLane ||
        std::max(relativeAlong, projected) < -totalLength ||
        std::min(relativeAlong, projected) - totalLength > MaximumBlockBumperGapCm)
        return Contact::Clear;

    const double duringEntry = relativeAlong + relativeForward * first;
    const double duringExit = relativeAlong + relativeForward * last;
    const bool frontAtConflict =
        std::max(duringEntry, duringExit) > 0.0 &&
        std::min(duringEntry, duringExit) - totalLength <= MaximumBlockBumperGapCm;
    if (frontAtConflict && playerPace <= MaximumLeadBlockSpeedCmS &&
        (input.MeasuredTrafficBrake || rivalPace <= MaximumQueuedRivalSpeedCmS))
        return Contact::Occupied;

    if (relativeAlong > totalLength && playerPace >= ReliefFrontSpeedCmS &&
        relativeForward >= ForwardReliefSpeedCmS)
        return Contact::Clear;
    return Contact::Ambiguous;
}
} // namespace

void RivalObstructionHistory::ClearEvidence() noexcept
{
    BlockedRun = 0.0;
    ClearRun = 0.0;
    EpisodeAge = 0.0;
    UncertainRun = 0.0;
    HandbackTime = 0.0;
    Episodes = 0;
    CountedRun = false;
    Phase = RivalObstructionPhase::Monitoring;
}

void RivalObstructionHistory::DiscardContact() noexcept
{
    ClearEvidence();
    HasMotion = false;
    Phase = RivalObstructionPhase::Unsupported;
}

void RivalObstructionHistory::Reset() noexcept
{
    Gate = -1;
    Actor = Placement = LastFrame = 0;
    LastRival = LastLeader = LastRivalVelocity = LastLeaderVelocity = {};
    DiscardContact();
}

RivalObstructionDecision RivalObstructionHistory::Current() const noexcept
{
    const auto cap = Phase == RivalObstructionPhase::Releasing
        ? std::lerp(InitialRecoveryCap, 1.0,
                    std::clamp(HandbackTime / RecoveryThrottleSeconds, 0.0, 1.0))
        : 1.0;
    return {Phase, Episodes, cap};
}

bool RivalObstructionHistory::ExcludesStallOrNewPass(int gate, std::uint64_t actor,
    std::uint64_t placement, std::uint64_t lastFrame) const noexcept
{
    using P = RivalObstructionPhase;
    return HasMotion && Actor != 0 && gate == Gate && actor == Actor &&
        placement == Placement && lastFrame == LastFrame &&
        (Phase == P::Blocking || Phase == P::ConfirmingClear);
}

PilotCommand RivalObstructionHistory::ApplyHandback(PilotCommand command) const noexcept
{
    if (Phase == RivalObstructionPhase::Releasing && !command.Brake && !command.Arrived &&
        std::isfinite(command.Throttle) && command.Throttle >= 0.0 &&
        command.Throttle <= 1.0)
        command.Throttle = std::min(command.Throttle, Current().RecoveryThrottleCeiling);
    return command;
}

RivalObstructionDecision RivalObstructionHistory::Observe(
    const RivalObstructionSample& input) noexcept
{
    using P = RivalObstructionPhase;
    const auto& s = input.Motion;
    if (!s.Simulation)
    {
        Reset();
        Phase = P::Legacy;
        return Current();
    }
    if (s.NextGate != Gate || s.ActorKey != Actor || input.Placement != Placement)
    {
        Reset();
        Gate = s.NextGate;
        Actor = s.ActorKey;
        Placement = input.Placement;
    }
    if (!s.Sequence || s.Sequence <= LastFrame)
    {
        // Retain the sequence watermark after duplicate/regressed input.
        DiscardContact();
        return Current();
    }
    const bool contiguous = LastFrame != 0 && s.Sequence - LastFrame == 1;
    LastFrame = s.Sequence;
    const Contact contact = Classify(input);
    if (contact == Contact::Unsupported)
    {
        DiscardContact();
        return Current();
    }

    const bool coherent = contiguous && HasMotion &&
        MotionCoherent(LastRival, s.Rival.Position, LastRivalVelocity,
            s.RivalVelocity, s.FrameSeconds) &&
        MotionCoherent(LastLeader, s.Leader.Position, LastLeaderVelocity,
            s.LeaderVelocity, s.FrameSeconds);
    LastRival = s.Rival.Position;
    LastLeader = s.Leader.Position;
    LastRivalVelocity = s.RivalVelocity;
    LastLeaderVelocity = s.LeaderVelocity;
    HasMotion = true;
    if (!coherent)
    {
        // An unexplained step establishes a new baseline, not elapsed
        // time, a repeated obstruction episode or a clear corridor.
        ClearEvidence();
        return Current();
    }

    const double dt = s.FrameSeconds;
    const bool owned = Phase == P::Blocking || Phase == P::ConfirmingClear;
    if (!owned && Episodes)
    {
        EpisodeAge += dt;
        if (EpisodeAge >= EpisodeLookbackSeconds)
        {
            Episodes = 0;
            EpisodeAge = 0.0;
        }
    }

    if (contact == Contact::Occupied)
    {
        ClearRun = UncertainRun = HandbackTime = 0.0;
        BlockedRun = std::min(BlockConfirmationSeconds, BlockedRun + dt);
        if (!CountedRun && BlockedRun >= MinimumEpisodeSeconds)
        {
            Episodes = std::min(2U, Episodes + 1U);
            CountedRun = true;
        }
        Phase = owned || Episodes >= 2 || BlockedRun >= BlockConfirmationSeconds
            ? P::Blocking : P::Monitoring;
        return Current();
    }

    BlockedRun = 0.0;
    if (contact == Contact::Ambiguous)
    {
        // An accelerating but still overlapping leader is not yet clear.
        // Don't extend old brake/queue evidence indefinitely on ambiguity.
        ClearRun = 0.0;
        UncertainRun += dt;
        if (UncertainRun > MaximumAmbiguousSeconds)
            ClearEvidence();
        return Current();
    }

    UncertainRun = 0.0;
    ClearRun = std::min(ClearConfirmationSeconds, ClearRun + dt);
    if (ClearRun >= EpisodeSeparatingSeconds)
        CountedRun = false;
    if (owned)
    {
        Phase = ClearRun >= ClearConfirmationSeconds ? P::Releasing : P::ConfirmingClear;
        HandbackTime = 0.0;
    }
    else if (Phase == P::Releasing)
    {
        HandbackTime = std::min(RecoveryThrottleSeconds, HandbackTime + dt);
        if (HandbackTime >= RecoveryThrottleSeconds)
            ClearEvidence();
    }
    return Current();
}
} // namespace latebrake
