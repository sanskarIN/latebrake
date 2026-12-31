#include "AI/RivalPitMergeCourtesy.h"

#include "AI/FleetPassingLane.h"
#include "AI/RivalRouteProgress.h"
#include "Racing/RacePitService.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
constexpr double MinimumBayObservationSeconds = 0.15;
constexpr double ExitEvidenceLifetimeSeconds = 1.20;
constexpr double PreviewSeconds = 0.90;
constexpr double BaySettledSpeedCmS = 650.0;
constexpr double MinimumMergeSideSpeedCmS = 80.0;
constexpr double MinimumRivalApproachSpeedCmS = 500.0;
constexpr double MaximumPlayerSpeedCmS = 2600.0;
constexpr double MaximumDistanceToBayCm = 2800.0;
constexpr double LongitudinalReserveCm = 220.0;
constexpr double LateralReserveCm = 50.0;

struct LaneBody final
{
    double Along = 0.0;
    double Side = 0.0;
    double Forward = 0.0;
    double SideSpeed = 0.0;
    double HalfLength = 0.0;
    double HalfWidth = 0.0;
};

double Dot(CircuitPoint value, CircuitPoint axis) noexcept
{
    return value.X * axis.X + value.Y * axis.Y;
}

LaneBody ProjectBody(const FleetIncomingStraight& straight,
    CircuitPose pose, CircuitPoint velocity) noexcept
{
    const auto bounds = MakeStartGridRect(pose);
    return {FleetLaneAlong(straight, pose.Position),
        FleetLaneLateral(straight, pose.Position),
        Dot(velocity, straight.Forward), Dot(velocity, straight.Right),
        StartGridProjectionRadius(bounds, straight.Forward.X, straight.Forward.Y),
        StartGridProjectionRadius(bounds, straight.Right.X, straight.Right.Y)};
}

bool ValidMotorCommand(PilotCommand c) noexcept
{
    return std::isfinite(c.Throttle) && c.Throttle >= 0.0 && c.Throttle <= 1.0 &&
        std::isfinite(c.Steering) && std::abs(c.Steering) <= 1.0;
}

RivalPitMergeDecision PassThrough(PilotCommand c, PitMergeStatus why) noexcept
{
    return {c, why, -1.0, 1.0};
}

bool BodyOnApproach(const FleetIncomingStraight& straight, CircuitPose pose,
    CircuitPoint velocity, double maxSpeed, double maxYaw) noexcept
{
    const double yaw = std::remainder(pose.HeadingDegrees - straight.Heading, 360.0);
    if (!std::isfinite(yaw) || std::abs(yaw) > maxYaw ||
        !std::isfinite(velocity.X) || !std::isfinite(velocity.Y) ||
        std::hypot(velocity.X, velocity.Y) > maxSpeed ||
        !FleetLanePoseFitsSlab(pose, straight.Slab))
    {
        return false;
    }
    const double along = FleetLaneAlong(straight, pose.Position);
    return along >= -straight.LengthCm && along <= 0.0;
}
} // namespace

void RivalPitMergeCourtesy::Reset() noexcept
{
    Gate = -1;
    Actor = 0;
    Sequence = 0;
    ObservedBaySeconds = 0.0;
    ExitEvidenceSeconds = 0.0;
    PreviousPlayerPosition = {};
    PreviousPlayerVelocity = {};
    SeenInBay = false;
    HasPreviousPlayer = false;
}

RivalPitMergeDecision RivalPitMergeCourtesy::Apply(
    PilotCommand command, const RivalLocalHeadwaySample& s) noexcept
{
    if (!s.Simulation)
    {
        Reset();
        return PassThrough(command, PitMergeStatus::Legacy);
    }
    if (!ValidMotorCommand(command))
    {
        Reset();
        return PassThrough({}, PitMergeStatus::Unavailable);
    }
    if (!s.Qualified || !IsCircuitGate(s.NextGate) ||
        s.ActorKey == 0 || s.Sequence == 0 ||
        !RivalRouteProgress::HasQualifiedFrameTime(s.FrameSeconds))
    {
        Reset();
        return PassThrough(command, PitMergeStatus::Unavailable);
    }
    if (Gate != s.NextGate || Actor != s.ActorKey)
    {
        Reset();
        Gate = s.NextGate;
        Actor = s.ActorKey;
    }
    if (s.Sequence <= Sequence)
    {
        // Reset the dwell without lowering the actor's accepted sequence.
        ObservedBaySeconds = 0.0;
        ExitEvidenceSeconds = 0.0;
        SeenInBay = false;
        HasPreviousPlayer = false;
        return PassThrough(command, PitMergeStatus::Unavailable);
    }
    Sequence = s.Sequence;

    const auto straight = DescribeFleetIncomingStraight(s.NextGate);
    const double bayAlong = FleetLaneAlong(straight, RacePitBay);
    const double baySide = FleetLaneLateral(straight, RacePitBay);
    if (bayAlong <= -straight.LengthCm || bayAlong >= 0.0 ||
        std::abs(baySide) < RacePitBayRadiusCm ||
        !FleetLanePoseFitsSlab({RacePitBay, straight.Heading}, straight.Slab) ||
        !BodyOnApproach(straight, s.Rival, s.RivalVelocity, 10000.0, 32.0) ||
        !BodyOnApproach(straight, s.Leader, s.LeaderVelocity,
            MaximumPlayerSpeedCmS, 65.0))
    {
        ObservedBaySeconds = 0.0;
        ExitEvidenceSeconds = 0.0;
        SeenInBay = false;
        HasPreviousPlayer = false;
        return PassThrough(command, PitMergeStatus::OtherCorridor);
    }

    const double dt = s.FrameSeconds;
    bool continuousSample = false;
    if (HasPreviousPlayer)
    {
        const double measuredX = s.Leader.Position.X - PreviousPlayerPosition.X;
        const double measuredY = s.Leader.Position.Y - PreviousPlayerPosition.Y;
        const double expectedX = 0.5 * (s.LeaderVelocity.X + PreviousPlayerVelocity.X) * dt;
        const double expectedY = 0.5 * (s.LeaderVelocity.Y + PreviousPlayerVelocity.Y) * dt;
        // Nearby teleports or replacement pawn poses are not pit egress.
        // A fresh physically contiguous observation sequence must re-arm it.
        const double tolerance = 20.0 + 0.15 * std::hypot(expectedX, expectedY);
        continuousSample =
            std::hypot(measuredX - expectedX, measuredY - expectedY) <= tolerance;
        if (!continuousSample)
        {
            ObservedBaySeconds = 0.0;
            ExitEvidenceSeconds = 0.0;
            SeenInBay = false;
        }
    }
    PreviousPlayerPosition = s.Leader.Position;
    PreviousPlayerVelocity = s.LeaderVelocity;
    HasPreviousPlayer = true;
    const auto inspect = [&](PitMergeStatus status) noexcept
    {
        return RivalPitMergeDecision{command, status, -1.0, 1.0,
            ObservedBaySeconds, ExitEvidenceSeconds};
    };
    const auto rival = ProjectBody(straight, s.Rival, s.RivalVelocity);
    const auto player = ProjectBody(straight, s.Leader, s.LeaderVelocity);
    const bool lowSpeedInBay =
        IsInRacePitBay(s.Leader.Position.X, s.Leader.Position.Y) &&
        std::hypot(s.LeaderVelocity.X, s.LeaderVelocity.Y) <= BaySettledSpeedCmS;
    if (lowSpeedInBay)
    {
        ObservedBaySeconds = std::min(MinimumBayObservationSeconds,
            ObservedBaySeconds + (continuousSample ? dt : 0.0));
        if (ObservedBaySeconds >= MinimumBayObservationSeconds - 1.0e-9)
        {
            SeenInBay = true;
            ExitEvidenceSeconds = ExitEvidenceLifetimeSeconds;
        }
    }
    else
    {
        ObservedBaySeconds = 0.0;
        ExitEvidenceSeconds = std::max(0.0, ExitEvidenceSeconds - dt);
        if (ExitEvidenceSeconds <= 1.0e-9) SeenInBay = false;
    }
    if (!SeenInBay)
        return inspect(lowSpeedInBay ?
            PitMergeStatus::ObservingBay : PitMergeStatus::Clear);

    // Location is evidence of where the car was, not a signal that the
    // player requested service. A parked player, outward motion or a
    // car already behind the rival does not need an override.
    const double rivalDistanceToBay = bayAlong - rival.Along;
    const double ahead = player.Along - rival.Along;
    if (std::copysign(1.0, baySide) * player.SideSpeed > -MinimumMergeSideSpeedCmS ||
        rival.Forward < MinimumRivalApproachSpeedCmS || player.Forward < -100.0 ||
        rivalDistanceToBay < -500.0 || rivalDistanceToBay > MaximumDistanceToBayCm ||
        ahead <= 0.0)
    {
        return inspect(PitMergeStatus::WatchingExit);
    }

    double first = 0.0, last = PreviewSeconds;
    const double alongClear =
        rival.HalfLength + player.HalfLength + LongitudinalReserveCm;
    const double sideClear = rival.HalfWidth + player.HalfWidth + LateralReserveCm;
    if (!ClipFleetPassAxis(ahead, player.Forward - rival.Forward, alongClear, first, last) ||
        !ClipFleetPassAxis(player.Side - rival.Side,
            player.SideSpeed - rival.SideSpeed, sideClear, first, last))
    {
        return inspect(PitMergeStatus::WatchingExit);
    }

    // Start slowing before simultaneous lane overlap. This is advisory:
    // established traffic logic retains real service brake authority.
    const double cap = 0.35 * std::clamp((first - 0.08) /
        (PreviewSeconds - 0.08), 0.0, 1.0);
    if (!command.Brake && !command.Arrived)
        command.Throttle = std::min(command.Throttle, cap);
    return {command, PitMergeStatus::Yielding, first, cap,
        ObservedBaySeconds, ExitEvidenceSeconds};
}
} // namespace latebrake
