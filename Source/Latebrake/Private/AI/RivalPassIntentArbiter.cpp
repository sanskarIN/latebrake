#include "AI/RivalPassIntentArbiter.h"

#include "AI/FleetPassingLane.h"
#include "AI/RivalRouteProgress.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
constexpr double ForecastSeconds = 0.80;
constexpr double MinimumEvidenceSeconds = 0.12;
constexpr double FullFilterResponseSeconds = 0.20;
constexpr double MaximumAccelerationCmS2 = 1800.0;
constexpr double MinUsefulAccelerationCmS2 = 180.0;
constexpr double ForecastGapCenterCm = 825.0;
constexpr double ForecastGapHalfCm = 1175.0;
constexpr double MinimumProposalOffsetCm = 300.0;
constexpr double LateralSideAllowanceCm = 25.0;

struct MeasuredPose final
{
    double Along = 0.0;
    double Side = 0.0;
    double Forward = 0.0;
    double Lateral = 0.0;
    double HalfWidth = 0.0;
    bool Qualified = false;
};

MeasuredPose ObserveStraightBody(const FleetIncomingStraight& frame,
    CircuitPose body, CircuitPoint velocity) noexcept
{
    const double yaw = std::remainder(body.HeadingDegrees - frame.Heading, 360.0);
    if (!std::isfinite(yaw) || std::abs(yaw) > 30.0 ||
        !std::isfinite(velocity.X) || !std::isfinite(velocity.Y) ||
        std::hypot(velocity.X, velocity.Y) > 10000.0 ||
        !FleetLanePoseFitsSlab(body, frame.Slab))
        return {};

    const double u = velocity.X * frame.Forward.X + velocity.Y * frame.Forward.Y;
    const double v = velocity.X * frame.Right.X + velocity.Y * frame.Right.Y;
    const double along = FleetLaneAlong(frame, body.Position);
    const double side = FleetLaneLateral(frame, body.Position);
    const auto box = MakeStartGridRect(body);
    const double width = StartGridProjectionRadius(box, frame.Right.X, frame.Right.Y);
    return {along, side, u, v, width, along >= -frame.LengthCm && along <= 0.0 &&
        u >= 0.0 && width > 0.0};
}

bool ConsistentMotion(double displacement, double startSpeed,
                      double endSpeed, double frameSeconds) noexcept
{
    const double expected = 0.5 * (startSpeed + endSpeed) * frameSeconds;
    return std::abs(displacement - expected) <=
        12.0 + 0.15 * std::abs(expected);
}

bool SweptCurveEntersLane(double offset, double lateralVelocity,
    double acceleration, double margin, double first, double last) noexcept
{
    const auto at = [&](double t) noexcept
    {
        return std::fma(std::fma(0.5 * acceleration, t, lateralVelocity), t, offset);
    };
    double lo = std::min(at(first), at(last));
    double hi = std::max(at(first), at(last));
    if (acceleration != 0.0)
    {
        const double turn = -lateralVelocity / acceleration;
        if (turn > first && turn < last)
        {
            const double turningSide = at(turn);
            lo = std::min(lo, turningSide);
            hi = std::max(hi, turningSide);
        }
    }
    return lo < margin && hi > -margin;
}

bool ValidCommand(PilotCommand c) noexcept
{
    return std::isfinite(c.Throttle) && c.Throttle >= 0.0 &&
        c.Throttle <= 1.0 && std::isfinite(c.Steering) &&
        std::abs(c.Steering) <= 1.0;
}
} // namespace

void RivalPassIntentArbiter::Reset() noexcept
{
    Gate = -1;
    Actor = 0;
    Sequence = 0;
    PriorSide = 0.0;
    PriorAlong = 0.0;
    PriorLateral = 0.0;
    PriorForward = 0.0;
    FilteredAcceleration = 0.0;
    EvidenceSeconds = 0.0;
    HasPrior = false;
}

RivalPassIntentDecision RivalPassIntentArbiter::Apply(
    PilotCommand route, RivalPassOutput proposal,
    const RivalLocalHeadwaySample& actual, bool previouslyCommitted) noexcept
{
    const auto preserve = [&](PassIntentDisposition reason) noexcept
    {
        return RivalPassIntentDecision{proposal, reason};
    };
    if (!actual.Simulation)
    {
        Reset();
        return preserve(PassIntentDisposition::Legacy);
    }
    if (!ValidCommand(route) || !ValidCommand(proposal.Command))
    {
        Reset();
        return {{}, PassIntentDisposition::Unavailable};
    }
    if (!IsCircuitGate(actual.NextGate) || !actual.Qualified ||
        actual.ActorKey == 0 || actual.Sequence == 0 ||
        !RivalRouteProgress::HasQualifiedFrameTime(actual.FrameSeconds))
    {
        Reset();
        return preserve(PassIntentDisposition::Unavailable);
    }
    if (Gate != actual.NextGate || Actor != actual.ActorKey)
    {
        Reset();
        Gate = actual.NextGate;
        Actor = actual.ActorKey;
    }
    if (actual.Sequence <= Sequence)
    {
        HasPrior = false;
        FilteredAcceleration = 0.0;
        EvidenceSeconds = 0.0;
        return preserve(PassIntentDisposition::Unavailable);
    }
    Sequence = actual.Sequence;
    const auto frame = DescribeFleetIncomingStraight(actual.NextGate);
    const auto self = ObserveStraightBody(frame, actual.Rival, actual.RivalVelocity);
    const auto leader = ObserveStraightBody(frame, actual.Leader, actual.LeaderVelocity);
    if (!self.Qualified || !leader.Qualified)
    {
        HasPrior = false;
        FilteredAcceleration = 0.0;
        EvidenceSeconds = 0.0;
        return preserve(PassIntentDisposition::Unavailable);
    }

    const double dt = actual.FrameSeconds;
    if (HasPrior && ConsistentMotion(leader.Side - PriorSide,
            PriorLateral, leader.Lateral, dt) &&
        ConsistentMotion(leader.Along - PriorAlong,
            PriorForward, leader.Forward, dt))
    {
        const double acceleration = (leader.Lateral - PriorLateral) / dt;
        const double supported = std::clamp(acceleration,
            -MaximumAccelerationCmS2, MaximumAccelerationCmS2);
        const double mix = std::min(1.0, dt / FullFilterResponseSeconds);
        FilteredAcceleration = std::lerp(FilteredAcceleration, supported, mix);
        EvidenceSeconds = std::min(MinimumEvidenceSeconds, EvidenceSeconds + dt);
    }
    else
    {
        FilteredAcceleration = 0.0;
        EvidenceSeconds = 0.0;
    }
    HasPrior = true;
    PriorSide = leader.Side;
    PriorAlong = leader.Along;
    PriorLateral = leader.Lateral;
    PriorForward = leader.Forward;

    if (EvidenceSeconds < MinimumEvidenceSeconds - 1.0e-9)
        return preserve(PassIntentDisposition::Observing);
    if (!proposal.Passing || route.Arrived || route.Brake ||
        proposal.Command.Arrived || proposal.Command.Brake ||
        !std::isfinite(proposal.TargetLaneOffsetCm) ||
        std::abs(proposal.TargetLaneOffsetCm) < MinimumProposalOffsetCm ||
        std::abs(proposal.TargetLaneOffsetCm) > RivalStraightPassAssist::LaneOffsetCm)
    {
        return preserve(PassIntentDisposition::Clear);
    }

    // Test only the actual already-proposed lane; there is no exposed
    // player steering command and no inferred hidden human input.
    const double offset = leader.Side - proposal.TargetLaneOffsetCm;
    if (std::abs(FilteredAcceleration) < MinUsefulAccelerationCmS2 ||
        offset * FilteredAcceleration >= 0.0)
    {
        return preserve(PassIntentDisposition::Clear);
    }
    double first = 0.0, last = ForecastSeconds;
    if (!ClipFleetPassAxis(leader.Along - self.Along - ForecastGapCenterCm,
            leader.Forward - self.Forward, ForecastGapHalfCm, first, last))
    {
        return preserve(PassIntentDisposition::Clear);
    }
    const double margin = self.HalfWidth + leader.HalfWidth + LateralSideAllowanceCm;
    // Owner separation: an existing static/constant-velocity conflict
    // remains the established traffic controller's responsibility.
    if (SweptCurveEntersLane(offset, leader.Lateral, 0.0, margin, first, last) ||
        !SweptCurveEntersLane(offset, leader.Lateral, FilteredAcceleration,
            margin, first, last))
    {
        return preserve(PassIntentDisposition::Clear);
    }

    if (!previouslyCommitted)
    {
        route.Throttle = std::min(route.Throttle, proposal.Command.Throttle);
        return {{route, false, 0.0}, PassIntentDisposition::Veto};
    }
    route.Throttle = 0.0;
    route.Brake = true;
    return {{route, false, 0.0}, PassIntentDisposition::Abort};
}
} // namespace latebrake
