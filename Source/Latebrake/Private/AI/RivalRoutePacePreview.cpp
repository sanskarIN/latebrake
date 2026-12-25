#include "AI/RivalRoutePacePreview.h"

#include "AI/FleetLineAim.h"
#include "AI/RivalRouteProgress.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
constexpr double ShortAuthoredExitCm = NorthY - SouthY;
constexpr double LongAuthoredExitCm = EastX - WestX;
constexpr double NominalTightBendSpeed = 1250.0;
constexpr double NominalRoomyBendSpeed = 1550.0;
constexpr double ExitOpenSpeedIncrement = 700.0;
constexpr double BrakingReserveCm = 380.0;
constexpr double MinimumAlignment = 0.65;

struct BendGeometry final
{
    double ExitLength = 0.0;
    double NominalSpeed = 0.0;
    bool Qualified = false;
};

bool FinitePositive(double value, double maximum) noexcept
{
    return std::isfinite(value) && value > 0.0 && value <= maximum;
}

bool ValidCommand(PilotCommand c) noexcept
{
    return std::isfinite(c.Throttle) && c.Throttle >= 0.0 &&
        c.Throttle <= 1.0 && std::isfinite(c.Steering) &&
        std::abs(c.Steering) <= 1.0;
}

double Dot(CircuitPoint a, CircuitPoint b) noexcept
{
    return a.X * b.X + a.Y * b.Y;
}

BendGeometry DescribeBend(int gate) noexcept
{
    if (!IsCircuitGate(gate))
        return {};
    const auto incoming = DescribeFleetIncomingStraight(gate);
    const auto outgoing = DescribeFleetIncomingStraight((gate + 1) % CircuitGateCount);
    const CircuitPoint nextVector{
        outgoing.Gate.X - incoming.Gate.X,
        outgoing.Gate.Y - incoming.Gate.Y};
    const double length = std::hypot(nextVector.X, nextVector.Y);
    const double forwardReach = Dot(nextVector, outgoing.Forward);
    const double incomingTurnDot = Dot(incoming.Forward, outgoing.Forward);
    // This narrow model is only certified by the tracked right-angle
    // starter layout. No hidden radius, friction peeking, or generic map
    // optimizations are inferred from a point list.
    if (incoming.Slab < 0 || outgoing.Slab < 0 ||
        !FinitePositive(length, LongAuthoredExitCm + 1.0) ||
        length < ShortAuthoredExitCm - 1.0 ||
        std::abs(length - outgoing.LengthCm) > 1.0 ||
        std::abs(forwardReach - length) > 1.0 ||
        std::abs(incomingTurnDot) > 1.0e-9)
    {
        return {};
    }

    // An authored short exit warrants less pace than the roomy one. These
    // conservative game-tuning endpoints do not claim a physical radius.
    const double room = std::clamp(
        (length - ShortAuthoredExitCm) / (LongAuthoredExitCm - ShortAuthoredExitCm),
        0.0, 1.0);
    return {length, NominalTightBendSpeed +
        (NominalRoomyBendSpeed - NominalTightBendSpeed) * room, true};
}

double BackPropagate(double cornerSpeed, double deceleration, double distance) noexcept
{
    const double runway = std::max(0.0, distance - BrakingReserveCm);
    return std::sqrt(cornerSpeed * cornerSpeed + 2.0 * deceleration * runway);
}

RivalRoutePaceDecision Fallback(PilotCommand c, RoutePaceStatus status) noexcept
{
    return {c, status, RoutePaceConstraint::None, 0.0, 0.0, 0.0, 0.0};
}
} // namespace

void RivalRoutePacePreview::Reset() noexcept
{
    LastGate = -1;
    HasCeiling = false;
    AppliedCeiling = 0.0;
    StableReleaseSeconds = 0.0;
}

RivalRoutePaceDecision RivalRoutePacePreview::Apply(
    PilotCommand command, const RivalRoutePaceSample& s) noexcept
{
    if (!s.Simulation)
    {
        Reset();
        return Fallback(command, RoutePaceStatus::LegacyMode);
    }
    if (!ValidCommand(command))
    {
        Reset();
        return Fallback({}, RoutePaceStatus::InvalidObservation);
    }
    if (!s.PhysicsReady || !IsCircuitGate(s.NextGate) ||
        !RivalRouteProgress::HasQualifiedFrameTime(s.FrameSeconds) ||
        !FinitePositive(s.PlanarSpeed, 10000.0) ||
        !FinitePositive(s.ForwardSpeed, s.PlanarSpeed + 1.0) ||
        !FinitePositive(s.SafeDeceleration, 3000.0) ||
        s.SafeDeceleration < 1.0 ||
        !FinitePositive(s.LateralGripFraction, 1.0))
    {
        Reset();
        return Fallback(command, RoutePaceStatus::InvalidObservation);
    }

    const auto straight = DescribeFleetIncomingStraight(s.NextGate);
    const double along = FleetLaneAlong(straight, s.Pose.Position);
    const double distance = -along;
    const double progress = straight.LengthCm - distance;
    const double headingError = std::remainder(
        s.Pose.HeadingDegrees - straight.Heading, 360.0);
    if (!std::isfinite(distance) || distance < 0.0 ||
        distance > straight.LengthCm || !std::isfinite(headingError) ||
        std::abs(headingError) > 30.0 ||
        s.ForwardSpeed < std::max(150.0, s.PlanarSpeed * MinimumAlignment) ||
        !FleetLanePoseFitsSlab(s.Pose, straight.Slab))
    {
        Reset();
        return Fallback(command, RoutePaceStatus::OutsideSupportedGeometry);
    }

    const int following = (s.NextGate + 1) % CircuitGateCount;
    const int previous = (s.NextGate + CircuitGateCount - 1) % CircuitGateCount;
    const auto currentBend = DescribeBend(s.NextGate);
    const auto followingBend = DescribeBend(following);
    const auto previousBend = DescribeBend(previous);
    if (!currentBend.Qualified || !followingBend.Qualified ||
        !previousBend.Qualified ||
        std::abs(previousBend.ExitLength - straight.LengthCm) > 1.0)
    {
        Reset();
        return Fallback(command, RoutePaceStatus::OutsideSupportedGeometry);
    }

    const double gripSpeedScale = std::sqrt(s.LateralGripFraction);
    const double currentCeiling = BackPropagate(
        currentBend.NominalSpeed * gripSpeedScale, s.SafeDeceleration, distance);
    const double followingCeiling = BackPropagate(
        followingBend.NominalSpeed * gripSpeedScale, s.SafeDeceleration,
        distance + currentBend.ExitLength);
    double exitCeiling = 0.0;
    double rawCeiling = currentCeiling;
    auto constraint = RoutePaceConstraint::CurrentBend;
    if (followingCeiling < rawCeiling)
    {
        rawCeiling = followingCeiling;
        constraint = RoutePaceConstraint::FollowingBend;
    }
    if (progress <= ExitBlendDistanceCm)
    {
        const double exitFraction = std::clamp(progress / ExitBlendDistanceCm, 0.0, 1.0);
        // Short exit recovery is tied to observed physical distance since
        // the last verified gate, not elapsed wall time or target proximity.
        exitCeiling = (previousBend.NominalSpeed + ExitOpenSpeedIncrement *
            exitFraction) * gripSpeedScale;
        if (exitCeiling < rawCeiling)
        {
            rawCeiling = exitCeiling;
            constraint = RoutePaceConstraint::PreviousBendExit;
        }
    }

    if (LastGate != s.NextGate)
    {
        Reset();
        LastGate = s.NextGate;
    }
    if (!HasCeiling || rawCeiling <= AppliedCeiling)
    {
        // A real reduction in runway, grip or brake capacity applies now.
        AppliedCeiling = rawCeiling;
        StableReleaseSeconds = 0.0;
        HasCeiling = true;
    }
    else
    {
        StableReleaseSeconds = std::min(
            ReleaseDwellSeconds, StableReleaseSeconds + s.FrameSeconds);
        if (StableReleaseSeconds >= ReleaseDwellSeconds - 1.0e-9)
            AppliedCeiling = std::min(rawCeiling,
                AppliedCeiling + RisePerSecond * s.FrameSeconds);
    }

    if (!command.Brake && !command.Arrived)
    {
        const double brakeBand = 85.0 * gripSpeedScale;
        const double coastBand = 140.0 * gripSpeedScale;
        if (s.PlanarSpeed > AppliedCeiling + brakeBand)
        {
            command.Throttle = 0.0;
            command.Brake = true;
        }
        else if (s.PlanarSpeed >= AppliedCeiling - coastBand)
        {
            const double margin = (AppliedCeiling - s.PlanarSpeed) / coastBand;
            command.Throttle = std::min(command.Throttle,
                0.10 + 0.20 * std::clamp(margin, 0.0, 1.0));
        }
    }
    return {command, RoutePaceStatus::Applied, constraint, AppliedCeiling,
        currentCeiling, followingCeiling, exitCeiling};
}
} // namespace latebrake
