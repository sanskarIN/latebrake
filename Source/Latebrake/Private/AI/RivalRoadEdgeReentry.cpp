#include "AI/RivalRoadEdgeReentry.h"

#include "AI/FleetLineAim.h"
#include "AI/RivalRouteProgress.h"
#include "Track/PlanarFootprintSweep.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace latebrake
{
namespace
{
constexpr double MaximumInnerOverrun = 450.0;
constexpr double MinimumEntryAfterGate = 1050.0;
constexpr double MinimumApproachRunway = 2400.0;
constexpr double MaximumSteerSpeed = 1250.0;
constexpr double MaximumSampleSpeed = 3800.0;
constexpr double MinimumForwardSpeed = 280.0;
constexpr double MaximumHeadingError = 32.0;
constexpr double TargetPadding = 85.0;
constexpr double MinimumLookAhead = 920.0;
constexpr double MaximumLookAhead = 1300.0;
constexpr double TrafficHorizon = 0.90;
constexpr double TrafficPadding = 65.0;

bool ValidCommand(PilotCommand command) noexcept
{
    return std::isfinite(command.Throttle) && command.Throttle >= 0.0 &&
        command.Throttle <= 1.0 && std::isfinite(command.Steering) &&
        std::abs(command.Steering) <= 1.0;
}

bool FiniteVelocity(CircuitPoint value, double maximum) noexcept
{
    return std::isfinite(value.X) && std::isfinite(value.Y) &&
        std::hypot(value.X, value.Y) <= maximum;
}

double Dot(CircuitPoint a, CircuitPoint b) noexcept
{
    return a.X * b.X + a.Y * b.Y;
}

bool FitsBlockWithRadius(CircuitPoint center,
    const CircuitCollisionBlock& block, double radius) noexcept
{
    return std::abs(center.X - block.Center.X) + radius <= block.ScaleX * 50.0 &&
        std::abs(center.Y - block.Center.Y) + radius <= block.ScaleY * 50.0;
}

bool MovingCenterMayIntersect(CircuitPoint separation, CircuitPoint relative,
    double extentX, double extentY, double horizon) noexcept
{
    const auto x = SolveFootprintAxisWindow(separation.X, relative.X, extentX, horizon);
    const auto y = SolveFootprintAxisWindow(separation.Y, relative.Y, extentY, horizon);
    // Malformed bounds cannot release a new steering override.
    return !x.Valid || !y.Valid ||
        (x.Intersects && y.Intersects &&
         std::max(x.EntrySeconds, y.EntrySeconds) <= std::min(x.ExitSeconds, y.ExitSeconds));
}

bool AuthoredGroundAndBarriersClear(
    CircuitPoint from, CircuitPoint target, double radius) noexcept
{
    bool fullySupported = false;
    const CircuitPoint motion{target.X - from.X, target.Y - from.Y};
    for (int i = 0; i < CircuitCollisionBlockCount; ++i)
    {
        const auto block = PlannedCollisionBlock(i);
        if (!IsValidCollisionBlock(block)) return false;
        if (block.Style == CollisionBlockStyle::Ground &&
            FitsBlockWithRadius(from, block, radius) &&
            FitsBlockWithRadius(target, block, radius))
        {
            // An axis-aligned ground rectangle is convex: this bounds
            // the entire translated, rotation-independent chassis radius.
            fullySupported = true;
        }
        if (block.Style == CollisionBlockStyle::Barrier &&
            MovingCenterMayIntersect(
                {from.X - block.Center.X, from.Y - block.Center.Y}, motion,
                block.ScaleX * 50.0 + radius,
                block.ScaleY * 50.0 + radius, 1.0))
        {
            return false;
        }
    }
    return fullySupported;
}

bool PlayerCorridorMayConflict(const RivalLocalHeadwaySample& sample,
    CircuitPoint target, double forwardSpeed, double radius) noexcept
{
    const CircuitPoint self = sample.Rival.Position;
    const CircuitPoint other = sample.Leader.Position;
    const double length = std::hypot(target.X - self.X, target.Y - self.Y);
    if (!IsValidStartGridPose(sample.Leader) || !std::isfinite(length) ||
        length < 1.0 || !FiniteVelocity(sample.LeaderVelocity, 15000.0))
        return true;
    const double planSpeed = std::clamp(forwardSpeed, 500.0, MaximumSteerSpeed);
    const CircuitPoint predicted{
        (target.X - self.X) * planSpeed / length,
        (target.Y - self.Y) * planSpeed / length};
    const double envelope = 2.0 * radius + TrafficPadding;
    return MovingCenterMayIntersect({other.X - self.X, other.Y - self.Y},
        {sample.LeaderVelocity.X - predicted.X, sample.LeaderVelocity.Y - predicted.Y},
        envelope, envelope, std::min(TrafficHorizon, length / planSpeed));
}
} // namespace

void RivalRoadEdgeReentry::ClearObservation() noexcept
{
    HasPrevious = false;
    Outside = 0.0;
    Settled = 0.0;
    Elapsed = 0.0;
    Active = false;
}

void RivalRoadEdgeReentry::Reset() noexcept
{
    ClearObservation();
    Gate = -1;
    LastFrame = 0;
    Retired = false;
}

RivalRoadEdgeDecision RivalRoadEdgeReentry::Apply(
    PilotCommand command, const RivalRoadEdgeSample& sample) noexcept
{
    const auto& s = sample.Traffic;
    const auto status = [&](RoadEdgeReentryStatus reason,
        CircuitPoint target = {}, double overrun = 0.0) noexcept
    {
        return RivalRoadEdgeDecision{command, reason, target, overrun, Outside, Settled};
    };
    if (!s.Simulation)
    {
        Reset();
        return status(RoadEdgeReentryStatus::Legacy);
    }
    if (!ValidCommand(command))
    {
        ClearObservation();
        command = {};
        return status(RoadEdgeReentryStatus::Unavailable);
    }
    if (Gate != s.NextGate)
    {
        Reset();
        Gate = s.NextGate;
    }
    if (!IsCircuitGate(s.NextGate) || s.Sequence == 0 || s.Sequence <= LastFrame ||
        !s.Qualified || s.ActorKey == 0 || !sample.OptionalSteeringAllowed || s.Passing ||
        !sample.GroundSampleLive || sample.GroundProbes < 2 || sample.GroundProbes > 4 ||
        !sample.SurfaceValid || !RivalRouteProgress::HasQualifiedFrameTime(s.FrameSeconds) ||
        !IsValidStartGridPose(s.Rival) || !FiniteVelocity(s.RivalVelocity, MaximumSampleSpeed))
    {
        if (Active) Retired = true;
        ClearObservation();
        LastFrame = std::max(LastFrame, s.Sequence);
        return status(RoadEdgeReentryStatus::Unavailable);
    }
    LastFrame = s.Sequence;
    if (Retired)
        return status(RoadEdgeReentryStatus::Expired);

    const auto frame = DescribeFleetIncomingStraight(s.NextGate);
    const auto slab = PlannedCollisionBlock(frame.Slab);
    const auto nextOutgoing = DescribeFleetIncomingStraight(
        (s.NextGate + 1) % CircuitGateCount);
    const double turn = frame.Forward.X * nextOutgoing.Forward.Y -
        frame.Forward.Y * nextOutgoing.Forward.X;
    const double along = FleetLaneAlong(frame, s.Rival.Position);
    const double side = FleetLaneLateral(frame, s.Rival.Position);
    const double blockSide = FleetLaneLateral(frame, slab.Center);
    const double inner = std::copysign(1.0, turn);
    const double roadHalf = 50.0 *
        (slab.ScaleX * std::abs(frame.Right.X) + slab.ScaleY * std::abs(frame.Right.Y));
    const double inwardSide = inner * (side - blockSide);
    const double overrun = inwardSide - roadHalf;
    const double forward = Dot(s.RivalVelocity, frame.Forward);
    const double headingError = std::remainder(s.Rival.HeadingDegrees - frame.Heading, 360.0);
    if (slab.Style != CollisionBlockStyle::Asphalt || !IsValidCollisionBlock(slab) ||
        std::abs(turn) < 0.99 || along < -frame.LengthCm + MinimumEntryAfterGate ||
        along > -MinimumApproachRunway || inwardSide < 0.0 ||
        overrun > MaximumInnerOverrun || std::abs(headingError) > MaximumHeadingError ||
        forward < MinimumForwardSpeed)
    {
        if (Active) Retired = true;
        ClearObservation();
        return status(RoadEdgeReentryStatus::OutsideSupportedShoulder, {}, overrun);
    }

    const double dt = s.FrameSeconds;
    const CircuitPoint center = s.Rival.Position;
    bool contiguous = false;
    if (HasPrevious)
    {
        const CircuitPoint measured{center.X - PreviousCenter.X, center.Y - PreviousCenter.Y};
        const CircuitPoint expected{
            0.5 * dt * (s.RivalVelocity.X + PreviousVelocity.X),
            0.5 * dt * (s.RivalVelocity.Y + PreviousVelocity.Y)};
        contiguous = std::hypot(measured.X - expected.X, measured.Y - expected.Y) <=
            20.0 + 0.15 * std::hypot(expected.X, expected.Y);
        if (!contiguous)
        {
            if (Active) Retired = true;
            ClearObservation();
        }
    }
    HasPrevious = true;
    PreviousCenter = center;
    PreviousVelocity = s.RivalVelocity;
    if (Retired)
        return status(RoadEdgeReentryStatus::Unavailable, {}, overrun);

    if (!Active)
    {
        const bool offInnerEdge = overrun >= 0.0 && sample.OffPavement &&
            !IsOnPavedSurface(center);
        Outside = offInnerEdge ? Outside + (contiguous ? dt : 0.0) : 0.0;
        if (Outside < ConfirmOutsideSeconds - 1.0e-9)
            return status(offInnerEdge ? RoadEdgeReentryStatus::Observing :
                RoadEdgeReentryStatus::OutsideSupportedShoulder, {}, overrun);
        Active = true;
    }

    Elapsed += dt;
    if (Elapsed >= MaximumAssistSeconds - 1.0e-9)
    {
        Retired = true;
        ClearObservation();
        return status(RoadEdgeReentryStatus::Expired, {}, overrun);
    }

    const bool fullRoad = FleetLanePoseFitsSlab(s.Rival, frame.Slab);
    Settled = fullRoad && !sample.OffPavement && contiguous ? Settled + dt : 0.0;
    if (Settled >= ConfirmReturnSeconds - 1.0e-9)
    {
        const auto returned = status(RoadEdgeReentryStatus::Returned, center, overrun);
        Retired = true;
        ClearObservation();
        return returned;
    }

    const double radius = std::hypot(GridPaddedHalfLengthCm, GridPaddedHalfWidthCm);
    const double lookAhead = std::clamp(forward * 0.70, MinimumLookAhead, MaximumLookAhead);
    const double landingSide =
        std::max(0.0, std::min(inwardSide, roadHalf - radius - TargetPadding));
    const auto target = FleetLaneWorld(frame, along + lookAhead, blockSide + inner * landingSide);
    if (!FleetLanePoseFitsSlab({target, frame.Heading}, frame.Slab) ||
        !AuthoredGroundAndBarriersClear(center, target, radius))
    {
        Retired = true;
        ClearObservation();
        return status(RoadEdgeReentryStatus::OutsideSupportedShoulder, {}, overrun);
    }
    if (PlayerCorridorMayConflict(s, target, forward, radius))
        return status(RoadEdgeReentryStatus::TrafficBlocked, target, overrun);

    if (command.Brake || command.Arrived)
        return status(RoadEdgeReentryStatus::Settling, target, overrun);
    if (std::hypot(s.RivalVelocity.X, s.RivalVelocity.Y) > MaximumSteerSpeed)
    {
        command.Throttle = std::min(command.Throttle, 0.20);
        return status(RoadEdgeReentryStatus::TooFast, target, overrun);
    }

    const double requested = std::atan2(target.Y - center.Y, target.X - center.X);
    const double heading = s.Rival.HeadingDegrees * std::numbers::pi / 180.0;
    const double error = std::remainder(requested - heading, 2.0 * std::numbers::pi);
    command.Steering = std::clamp(error / 0.82, -0.55, 0.55);
    command.Throttle = std::min(command.Throttle, 0.38);
    return status(fullRoad ? RoadEdgeReentryStatus::Settling :
        RoadEdgeReentryStatus::Reentering, target, overrun);
}
} // namespace latebrake
