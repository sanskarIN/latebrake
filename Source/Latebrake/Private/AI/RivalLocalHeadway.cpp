#include "AI/RivalLocalHeadway.h"

#include "AI/FleetPassingLane.h"
#include "AI/RivalRouteProgress.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
constexpr double PreviewSeconds = 0.65;
constexpr double LatestLeadCenterGapCm = 4500.0;
constexpr double StandstillBumperGapCm = 200.0;
constexpr double SideAllowanceCm = 35.0;
constexpr double SpeedCapResponseBandCmS = 380.0;
constexpr double DistanceResponseSeconds = 1.15;
constexpr double MaxHeadingErrorDegrees = 25.0;

struct BodyOnStraight final
{
    double Along = 0.0;
    double Side = 0.0;
    double ForwardSpeed = 0.0;
    double SideSpeed = 0.0;
    double HalfLength = 0.0;
    double HalfWidth = 0.0;
    bool Valid = false;
};

bool ValidCommand(PilotCommand command) noexcept
{
    return std::isfinite(command.Throttle) &&
        command.Throttle >= 0.0 && command.Throttle <= 1.0 &&
        std::isfinite(command.Steering) && std::abs(command.Steering) <= 1.0;
}

double Project(CircuitPoint point, CircuitPoint axis) noexcept
{
    return point.X * axis.X + point.Y * axis.Y;
}

// The same authored asphalt slab and conservative rectangular footprints
// already used by the portable fleet model; the live caller supplies the
// actual poses of the single rival and local player, not fleet placeholders.
BodyOnStraight DescribeBody(const FleetIncomingStraight& frame,
    CircuitPose pose, CircuitPoint observedVelocity) noexcept
{
    const double headingError = std::remainder(pose.HeadingDegrees -
        frame.Heading, 360.0);
    if (!std::isfinite(headingError) ||
        std::abs(headingError) > MaxHeadingErrorDegrees ||
        !std::isfinite(observedVelocity.X) ||
        !std::isfinite(observedVelocity.Y) ||
        std::hypot(observedVelocity.X, observedVelocity.Y) > 10000.0 ||
        !FleetLanePoseFitsSlab(pose, frame.Slab))
    {
        return {};
    }

    BodyOnStraight body;
    body.Along = FleetLaneAlong(frame, pose.Position);
    body.Side = FleetLaneLateral(frame, pose.Position);
    body.ForwardSpeed = Project(observedVelocity, frame.Forward);
    body.SideSpeed = Project(observedVelocity, frame.Right);
    const auto footprint = MakeStartGridRect(pose);
    body.HalfLength = StartGridProjectionRadius(
        footprint, frame.Forward.X, frame.Forward.Y);
    body.HalfWidth = StartGridProjectionRadius(
        footprint, frame.Right.X, frame.Right.Y);
    // A same-slab pose beyond its unverified next plane is not a leader
    // on this straight. The older gate/traffic/recovery logic owns it.
    body.Valid = body.Along >= -frame.LengthCm && body.Along <= 0.0 &&
        body.ForwardSpeed >= 0.0 &&
        body.HalfLength > 0.0 && body.HalfWidth > 0.0;
    return body;
}

RivalLocalHeadwayDecision PassThrough(
    PilotCommand command, LocalHeadwayStatus status) noexcept
{
    return {command, status, 0.0, 0.0, 0.0, 1.0};
}
} // namespace

void RivalLocalHeadway::Reset() noexcept
{
    Gate = -1;
    Actor = 0;
    Sequence = 0;
    FreshFrames = 0;
    Ceiling = 1.0;
}

RivalLocalHeadwayDecision RivalLocalHeadway::Apply(
    PilotCommand command, const RivalLocalHeadwaySample& s) noexcept
{
    if (!s.Simulation)
    {
        Reset();
        return PassThrough(command, LocalHeadwayStatus::LegacyMode);
    }
    if (!ValidCommand(command))
    {
        Reset();
        return PassThrough({}, LocalHeadwayStatus::Unavailable);
    }
    if (s.Passing)
    {
        // An already-authorized pass or return owns its lane/pace choice.
        // The existing swept traffic controller still checks that command.
        Reset();
        return PassThrough(command, LocalHeadwayStatus::BypassPassing);
    }
    if (!s.Qualified || !IsCircuitGate(s.NextGate) ||
        s.ActorKey == 0 || s.Sequence == 0 ||
        !RivalRouteProgress::HasQualifiedFrameTime(s.FrameSeconds))
    {
        // This is fail-open for the *optional pace cap*, never permission
        // for additional propulsion or a way past legacy emergency braking.
        Reset();
        return PassThrough(command, LocalHeadwayStatus::Unavailable);
    }
    if (Gate != s.NextGate || Actor != s.ActorKey)
    {
        Reset();
        Gate = s.NextGate;
        Actor = s.ActorKey;
    }
    if (s.Sequence <= Sequence)
    {
        // Keep the last accepted sequence, otherwise one cached snapshot
        // could be relabeled fresh immediately after tripping this branch.
        FreshFrames = 0;
        Ceiling = 1.0;
        return PassThrough(command, LocalHeadwayStatus::Stale);
    }
    Sequence = s.Sequence;
    if (!std::isfinite(s.SafeDeceleration) ||
        s.SafeDeceleration < 1.0 || s.SafeDeceleration > 3000.0)
    {
        FreshFrames = 0;
        Ceiling = 1.0;
        return PassThrough(command, LocalHeadwayStatus::Unavailable);
    }

    const auto frame = DescribeFleetIncomingStraight(s.NextGate);
    const auto self = DescribeBody(frame, s.Rival, s.RivalVelocity);
    const auto lead = DescribeBody(frame, s.Leader, s.LeaderVelocity);
    if (!self.Valid || !lead.Valid || self.ForwardSpeed < 200.0)
    {
        FreshFrames = 0;
        Ceiling = 1.0;
        return PassThrough(command, LocalHeadwayStatus::UnsupportedGeometry);
    }
    FreshFrames = std::min(MinimumFreshFrames, FreshFrames + 1U);

    const double centerGap = lead.Along - self.Along;
    const double relativeForward = lead.ForwardSpeed - self.ForwardSpeed;
    const double relativeSide = lead.SideSpeed - self.SideSpeed;
    double first = 0.0, last = PreviewSeconds;
    if (centerGap <= 0.0 || centerGap > LatestLeadCenterGapCm ||
        !ClipFleetPassAxis(lead.Side - self.Side, relativeSide,
            self.HalfWidth + lead.HalfWidth + SideAllowanceCm, first, last))
    {
        // Player gone from the supported lead corridor: don't keep an old
        // cap alive across a clean lane change, despawn or falling behind.
        Ceiling = 1.0;
        return PassThrough(command, LocalHeadwayStatus::Clear);
    }

    const double gap = centerGap - self.HalfLength - lead.HalfLength;
    const double minimumSweep = std::min(
        relativeForward * first, relativeForward * last);
    const double projected = gap + minimumSweep;
    const double desired = StandstillBumperGapCm + self.ForwardSpeed * HeadwaySeconds;
    const double spacingTarget = std::max(0.0,
        lead.ForwardSpeed + (projected - desired) / DistanceResponseSeconds);
    const double brakingTarget = std::sqrt(
        lead.ForwardSpeed * lead.ForwardSpeed + 2.0 * s.SafeDeceleration *
        std::max(0.0, projected - StandstillBumperGapCm));
    const double targetSpeed = std::min(spacingTarget, brakingTarget);
    if (FreshFrames < MinimumFreshFrames)
        return {command, LocalHeadwayStatus::Observing, gap, desired, targetSpeed, 1.0};

    const double targetCeiling = projected <= StandstillBumperGapCm ? 0.0 :
        std::clamp((targetSpeed - self.ForwardSpeed) / SpeedCapResponseBandCmS,
                   0.0, 1.0);
    const bool recovering = targetCeiling > Ceiling;
    if (recovering)
    {
        Ceiling = std::min(targetCeiling,
            Ceiling + ReleasePerSecond * s.FrameSeconds);
    }
    else
    {
        // Weakening braking or reducing gap cannot be rate-limited upward.
        Ceiling = targetCeiling;
    }

    if (!command.Brake && !command.Arrived)
        command.Throttle = std::min(command.Throttle, Ceiling);
    const auto status = Ceiling >= 1.0 ? LocalHeadwayStatus::Clear :
        (recovering ? LocalHeadwayStatus::Releasing : LocalHeadwayStatus::Following);
    return {command, status, gap, desired, targetSpeed, Ceiling};
}
} // namespace latebrake
