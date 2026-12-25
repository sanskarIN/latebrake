#include "AI/RivalGridLaunchExposure.h"

#include "AI/FleetLineAim.h"
#include "AI/RivalRouteProgress.h"
#include "Track/PlanarFootprintSweep.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
using Phase = GridLaunchPhase;
constexpr double AnchorPositionCm = 325.0;
constexpr double AnchorLaneCm = 180.0;
constexpr double RivalLaunchTravelCm = 1550.0;
constexpr double HumanLaunchTravelCm = 2200.0;
constexpr double MaximumHeadingDegrees = 27.0;
constexpr double MaximumLaunchSpeedCmS = 2700.0;
constexpr double MinimumRivalSpeedCmS = 230.0;
constexpr double PlayerInwardCmS = 110.0;
constexpr double MinimumFrontAtOverlapCm = 165.0;
constexpr double PaddedOverlapCm = 48.0;
constexpr double PositionToleranceCm = 80.0;
constexpr double ReleaseRate = 2.20;

enum class Contact { Clear, InwardFront, RemainingFront, RearOrSide };

struct Threat final
{
    Contact Kind = Contact::Clear;
    double At = 0.0;
    double Cap = 1.0;
};

double Dot(CircuitPoint p, CircuitPoint axis) noexcept
{
    return p.X * axis.X + p.Y * axis.Y;
}

CircuitPoint Delta(CircuitPoint a, CircuitPoint b) noexcept
{
    return {a.X - b.X, a.Y - b.Y};
}

bool FitsBand(const FleetIncomingStraight& road, CircuitPose pose, CircuitPose marked,
              double forward, double side) noexcept
{
    const auto delta = Delta(pose.Position, marked.Position);
    return std::abs(Dot(delta, road.Right)) <= side &&
        Dot(delta, road.Forward) >= -AnchorPositionCm && Dot(delta, road.Forward) <= forward &&
        std::abs(std::remainder(pose.HeadingDegrees - road.Heading, 360.0))
            <= MaximumHeadingDegrees &&
        FleetLanePoseFitsSlab(pose, road.Slab);
}

bool Valid(const RivalGridLaunchSample& input) noexcept
{
    const auto& s = input.Motion;
    return (input.StartPhase == RaceStartPhase::Go || input.StartPhase == RaceStartPhase::Racing) &&
        input.AtFirstUnverifiedGate && input.MeasuredLocalPair && !input.HigherPriorityTactics &&
        s.Qualified && !s.Passing && s.ActorKey && s.NextGate == 0 &&
        std::isfinite(input.AuthoritativeElapsedSeconds) &&
        input.AuthoritativeElapsedSeconds >= 0.0 &&
        input.AuthoritativeElapsedSeconds <= RivalGridLaunchExposure::LaunchWindowSeconds &&
        RivalRouteProgress::HasQualifiedFrameTime(s.FrameSeconds) &&
        std::hypot(s.RivalVelocity.X, s.RivalVelocity.Y) <= MaximumLaunchSpeedCmS &&
        std::hypot(s.LeaderVelocity.X, s.LeaderVelocity.Y) <= MaximumLaunchSpeedCmS &&
        std::isfinite(s.SafeDeceleration) && s.SafeDeceleration >= 1.0 &&
        s.SafeDeceleration <= 3000.0;
}

bool MotionMatches(CircuitPoint prior, CircuitPoint now, CircuitPoint priorVelocity,
    CircuitPoint velocity, double dt) noexcept
{
    const auto movement = Delta(now, prior);
    return std::hypot(movement.X - 0.5 * dt * (velocity.X + priorVelocity.X),
        movement.Y - 0.5 * dt * (velocity.Y + priorVelocity.Y)) <= PositionToleranceCm;
}

Threat Evaluate(const FleetIncomingStraight& road, const RivalLocalHeadwaySample& s) noexcept
{
    if (Dot(s.RivalVelocity, road.Forward) < MinimumRivalSpeedCmS ||
        Dot(s.LeaderVelocity, road.Forward) < 0.0)
        return {};

    const auto gap = Delta(s.Leader.Position, s.Rival.Position);
    const auto relative = Delta(s.LeaderVelocity, s.RivalVelocity);
    const auto contact = SweepPlanarFootprints({s.Rival, s.Leader, relative.X, relative.Y,
        RivalGridLaunchExposure::HorizonSeconds, PaddedOverlapCm});
    if (!contact.Valid || !contact.Intersects) return {};
    const double front = Dot(gap, road.Forward) +
        Dot(relative, road.Forward) * contact.EntrySeconds;
    if (front < MinimumFrontAtOverlapCm)
    {
        // Additional slowing is not justified if contact first arrives
        // from the rear or alongside, even after a prior frontal risk.
        return {Contact::RearOrSide, contact.EntrySeconds, 1.0};
    }
    const double side = Dot(gap, road.Right);
    const double sign = std::copysign(1.0, side);
    const bool inward = std::abs(side) >= 30.0 &&
        Dot(s.LeaderVelocity, road.Right) * sign <= -PlayerInwardCmS &&
        Dot(relative, road.Right) * sign < -60.0;
    const double brakeMargin = std::clamp(s.SafeDeceleration / 1800.0, 0.0, 1.0);
    const double urgency = contact.EntrySeconds / RivalGridLaunchExposure::HorizonSeconds;
    return {inward ? Contact::InwardFront : Contact::RemainingFront, contact.EntrySeconds,
            std::clamp(0.19 + 0.36 * urgency + 0.12 * brakeMargin, 0.19, 0.67)};
}

RivalGridLaunchDecision Output(PilotCommand command, Phase phase, double cap = 1.0,
    double when = 0.0) noexcept
{
    if (!command.Brake && !command.Arrived &&
        std::isfinite(command.Throttle) && command.Throttle >= 0.0 && command.Throttle <= 1.0)
        command.Throttle = std::min(command.Throttle, cap);
    return {command, phase, cap, when};
}
} // namespace

void RivalGridLaunchExposure::DropAnchor() noexcept
{
    ConflictDwell = ClearDwell = 0.0;
    Ceiling = 1.0;
    HasGridAnchor = HasMetered = HasObservation = false;
}

void RivalGridLaunchExposure::Reset() noexcept
{
    Prior = {};
    DropAnchor();
}

bool RivalGridLaunchExposure::HasSameEpoch(const RivalGridLaunchSample& s) const noexcept
{
    return Prior.SessionRevision == s.SessionRevision &&
        Prior.RivalPlacement == s.RivalPlacement && Prior.PlayerPlacement == s.PlayerPlacement &&
        Prior.Motion.ActorKey == s.Motion.ActorKey && Prior.Motion.NextGate == s.Motion.NextGate;
}

void RivalGridLaunchExposure::Remember(const RivalGridLaunchSample& s) noexcept
{
    Prior = s;
    HasObservation = true;
}

RivalGridLaunchDecision RivalGridLaunchExposure::Apply(
    PilotCommand command, const RivalGridLaunchSample& input) noexcept
{
    const auto& s = input.Motion;
    if (!s.Simulation)
    {
        Reset();
        return Output(command, Phase::Legacy);
    }
    if (!input.WorldFrame || input.WorldFrame <= Prior.WorldFrame)
    {
        // Scope changes never give stale data a new world-frame watermark.
        DropAnchor();
        return Output(command, Phase::Unavailable);
    }
    if (!HasSameEpoch(input))
        Reset();

    const auto road = DescribeFleetIncomingStraight(0);
    if (!Valid(input) ||
        !FitsBand(road, s.Rival, RivalStart, RivalLaunchTravelCm, 275.0) ||
        !FitsBand(road, s.Leader, PlayerStart, HumanLaunchTravelCm, 760.0))
    {
        Remember(input);
        DropAnchor();
        return Output(command, Phase::Unavailable);
    }

    const double elapsed = input.AuthoritativeElapsedSeconds - Prior.AuthoritativeElapsedSeconds;
    const bool coherent = HasObservation && input.WorldFrame - Prior.WorldFrame == 1 &&
        elapsed > 0.0 && elapsed <= 1.8 * s.FrameSeconds + 1.0e-6 &&
        MotionMatches(Prior.Motion.Rival.Position, s.Rival.Position, Prior.Motion.RivalVelocity,
                      s.RivalVelocity, s.FrameSeconds) &&
        MotionMatches(Prior.Motion.Leader.Position, s.Leader.Position, Prior.Motion.LeaderVelocity,
                      s.LeaderVelocity, s.FrameSeconds);
    if (!coherent) DropAnchor();

    if (!HasGridAnchor && input.StartPhase == RaceStartPhase::Go &&
        input.AuthoritativeElapsedSeconds <= LatestGridAnchorSeconds &&
        FitsBand(road, s.Rival, RivalStart, AnchorPositionCm, AnchorLaneCm) &&
        FitsBand(road, s.Leader, PlayerStart, AnchorPositionCm, AnchorLaneCm))
        HasGridAnchor = true;
    Remember(input);

    if (!HasGridAnchor) return Output(command, Phase::AwaitingGrid);
    if (!coherent) return Output(command, Phase::Observing);

    const auto threat = Evaluate(road, s);
    if (threat.Kind == Contact::RearOrSide)
    {
        ConflictDwell = ClearDwell = 0.0;
        Ceiling = 1.0;
        HasMetered = false;
        return Output(command, Phase::Parallel);
    }
    if (threat.Kind == Contact::InwardFront ||
        (HasMetered && threat.Kind == Contact::RemainingFront))
    {
        ClearDwell = 0.0;
        ConflictDwell = std::min(ConfirmConflictSeconds, ConflictDwell + s.FrameSeconds);
        if (!HasMetered && ConflictDwell < ConfirmConflictSeconds)
            return Output(command, Phase::Observing, 1.0, threat.At);
        HasMetered = true;
        Ceiling = std::min(Ceiling, threat.Cap);
        return Output(command, Phase::Metered, Ceiling, threat.At);
    }

    ConflictDwell = 0.0;
    if (!HasMetered) return Output(command, Phase::Parallel);
    ClearDwell = std::min(ConfirmClearSeconds, ClearDwell + s.FrameSeconds);
    if (ClearDwell < ConfirmClearSeconds)
        return Output(command, Phase::ClearDwell, Ceiling);
    Ceiling = std::min(1.0, Ceiling + ReleaseRate * s.FrameSeconds);
    if (Ceiling < 1.0)
        return Output(command, Phase::Handback, Ceiling);
    HasMetered = false;
    return Output(command, Phase::Parallel);
}
} // namespace latebrake
