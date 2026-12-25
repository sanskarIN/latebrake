#include "AI/RivalVerifiedTurnHandoff.h"

#include "AI/FleetLineAim.h"
#include "AI/RivalRouteProgress.h"
#include "Track/PlanarFootprintSweep.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
constexpr double OverlapInsetPaddingCm = 50.0;
constexpr double MinimumAimAdvanceCm = 125.0;
constexpr double MinimumLocalAimCm = 325.0;
constexpr double MaximumLocalAimCm = 485.0;
constexpr double MaximumLateralAimCm = 105.0;
constexpr double MaximumPlanarSpeedCmS = 2400.0;
constexpr double TrafficPreviewSeconds = 0.75;
constexpr double TrafficPaddingCm = 50.0;

struct Bounds final
{
    double Left = 0.0;
    double Right = 0.0;
    double Bottom = 0.0;
    double Top = 0.0;

    bool Valid() const noexcept { return Left < Right && Bottom < Top; }

    bool Contains(CircuitPoint point) const noexcept
    {
        return point.X >= Left && point.X <= Right &&
            point.Y >= Bottom && point.Y <= Top;
    }
};

double Dot(CircuitPoint a, CircuitPoint b) noexcept
{
    return a.X * b.X + a.Y * b.Y;
}

Bounds RoadBounds(const FleetIncomingStraight& segment) noexcept
{
    const auto block = PlannedCollisionBlock(segment.Slab);
    if (!IsValidCollisionBlock(block) || block.Style != CollisionBlockStyle::Asphalt)
        return {};
    return {block.Center.X - block.ScaleX * 50.0,
            block.Center.X + block.ScaleX * 50.0,
            block.Center.Y - block.ScaleY * 50.0,
            block.Center.Y + block.ScaleY * 50.0};
}

Bounds PaddedOverlap(Bounds a, Bounds b, double inset) noexcept
{
    if (!a.Valid() || !b.Valid()) return {};
    return {std::max(a.Left, b.Left) + inset, std::min(a.Right, b.Right) - inset,
            std::max(a.Bottom, b.Bottom) + inset, std::min(a.Top, b.Top) - inset};
}

double ForwardLimit(Bounds region, CircuitPoint gate, CircuitPoint forward) noexcept
{
    if (forward.X > 0.5) return region.Right - gate.X;
    if (forward.X < -0.5) return gate.X - region.Left;
    if (forward.Y > 0.5) return region.Top - gate.Y;
    return gate.Y - region.Bottom;
}

bool ValidVelocity(CircuitPoint p, double upper) noexcept
{
    return std::isfinite(p.X) && std::isfinite(p.Y) &&
        std::hypot(p.X, p.Y) <= upper;
}

bool PaddedSweepMayIntersect(CircuitPoint offset, CircuitPoint velocity,
    double extentX, double extentY, double horizon) noexcept
{
    const auto x = SolveFootprintAxisWindow(offset.X, velocity.X, extentX, horizon);
    const auto y = SolveFootprintAxisWindow(offset.Y, velocity.Y, extentY, horizon);
    return !x.Valid || !y.Valid || (x.Intersects && y.Intersects &&
        std::max(x.EntrySeconds, y.EntrySeconds) <= std::min(x.ExitSeconds, y.ExitSeconds));
}

bool CrossesAuthoredBarrier(CircuitPoint from, CircuitPoint aim,
                            double radius) noexcept
{
    const CircuitPoint path{aim.X - from.X, aim.Y - from.Y};
    for (int i = 0; i < CircuitCollisionBlockCount; ++i)
    {
        const auto block = PlannedCollisionBlock(i);
        if (!IsValidCollisionBlock(block)) return true;
        if (block.Style == CollisionBlockStyle::Barrier &&
            PaddedSweepMayIntersect(
                {from.X - block.Center.X, from.Y - block.Center.Y}, path,
                block.ScaleX * 50.0 + radius, block.ScaleY * 50.0 + radius, 1.0))
            return true;
    }
    return false;
}

bool PossiblePlayerContact(const RivalTurnHandoffSample& sample,
    CircuitPoint aim, double radius) noexcept
{
    if (!IsValidStartGridPose(sample.Player) ||
        !ValidVelocity(sample.PlayerVelocity, 15000.0))
        return true;
    const CircuitPoint path{aim.X - sample.Rival.Position.X,
                            aim.Y - sample.Rival.Position.Y};
    const double length = std::hypot(path.X, path.Y);
    if (length < 1.0) return true;
    const double motion = std::clamp(
        std::hypot(sample.RivalVelocity.X, sample.RivalVelocity.Y), 550.0, 1450.0);
    const double horizon = std::min(TrafficPreviewSeconds, length / motion);
    // Circumscribed chassis radii overapproximate both yaw envelopes.
    // The velocity prediction is still only advisory and short-lived.
    const double pads = 2.0 * radius + TrafficPaddingCm;
    return PaddedSweepMayIntersect(
        {sample.Player.Position.X - sample.Rival.Position.X,
         sample.Player.Position.Y - sample.Rival.Position.Y},
        {sample.PlayerVelocity.X - motion * path.X / length,
         sample.PlayerVelocity.Y - motion * path.Y / length}, pads, pads, horizon);
}

RivalTurnHandoffDecision WithoutAim(TurnHandoffStatus status) noexcept
{
    return {{}, status, 1.0, 0.0, 0.0};
}
} // namespace

void RivalVerifiedTurnHandoff::Reset() noexcept
{
    Crossed = -1;
    Outgoing = -1;
    HasPrior = false;
    Elapsed = 0.0;
    ExitEvidence = 0.0;
    PriorCenter = {};
    PriorVelocity = {};
}

void RivalVerifiedTurnHandoff::OnVerifiedGate(int crossed, int verifiedNext) noexcept
{
    Reset();
    if (!IsCircuitGate(crossed) ||
        verifiedNext != (crossed + 1) % CircuitGateCount)
        return;
    Crossed = crossed;
    Outgoing = verifiedNext;
}

RivalTurnHandoffDecision RivalVerifiedTurnHandoff::Observe(
    const RivalTurnHandoffSample& s) noexcept
{
    if (!s.Simulation)
    {
        Reset();
        return WithoutAim(TurnHandoffStatus::Legacy);
    }
    if (Crossed < 0)
        return WithoutAim(TurnHandoffStatus::Inactive);
    if (s.NextGate != Outgoing || !s.MeasuredPavedSupport ||
        s.AcceptedGroundProbes < 2 || s.AcceptedGroundProbes > 4 ||
        !s.TrafficObservationReady ||
        !RivalRouteProgress::HasQualifiedFrameTime(s.FrameSeconds) ||
        !IsValidStartGridPose(s.Rival) ||
        !ValidVelocity(s.RivalVelocity, MaximumPlanarSpeedCmS))
    {
        Reset();
        return WithoutAim(TurnHandoffStatus::Unavailable);
    }

    Elapsed += s.FrameSeconds;
    if (Elapsed >= MaximumSeconds - 1.0e-9)
    {
        Reset();
        return WithoutAim(TurnHandoffStatus::Expired);
    }

    const auto incoming = DescribeFleetIncomingStraight(Crossed);
    const auto outgoing = DescribeFleetIncomingStraight(Outgoing);
    const auto pivot = CircuitGate(Crossed);
    const double radius = std::hypot(GridPaddedHalfLengthCm, GridPaddedHalfWidthCm);
    const double inset = radius + OverlapInsetPaddingCm;
    const auto region = PaddedOverlap(RoadBounds(incoming), RoadBounds(outgoing), inset);
    const double turn = incoming.Forward.X * outgoing.Forward.Y -
        incoming.Forward.Y * outgoing.Forward.X;
    const double yawFromIncoming = std::remainder(
        s.Rival.HeadingDegrees - incoming.Heading, 360.0);
    const double yawToExit = std::remainder(
        s.Rival.HeadingDegrees - outgoing.Heading, 360.0);
    const double orientedYaw = std::copysign(1.0, turn) * yawFromIncoming;
    const CircuitPoint center = s.Rival.Position;
    const CircuitPoint fromGate{center.X - pivot.X, center.Y - pivot.Y};
    const double progress = Dot(fromGate, outgoing.Forward);
    if (std::abs(turn) < 0.99 || !region.Valid() || !region.Contains(center) ||
        orientedYaw < -20.0 || orientedYaw > 115.0 ||
        Dot(fromGate, incoming.Forward) < -110.0)
    {
        Reset();
        return WithoutAim(TurnHandoffStatus::Unavailable);
    }

    const double dt = s.FrameSeconds;
    if (HasPrior)
    {
        const double errorX = center.X - PriorCenter.X -
            0.5 * dt * (s.RivalVelocity.X + PriorVelocity.X);
        const double errorY = center.Y - PriorCenter.Y -
            0.5 * dt * (s.RivalVelocity.Y + PriorVelocity.Y);
        if (std::hypot(errorX, errorY) > 28.0)
        {
            Reset();
            return WithoutAim(TurnHandoffStatus::Unavailable);
        }
    }
    else
    {
        HasPrior = true;
        PriorCenter = center;
        PriorVelocity = s.RivalVelocity;
        return {{}, TurnHandoffStatus::Observing, 1.0, progress, 0.0};
    }
    PriorCenter = center;
    PriorVelocity = s.RivalVelocity;

    const double forward = Dot(s.RivalVelocity, outgoing.Forward);
    const bool physicallyEstablished = progress >= MinimumExitProgressCm &&
        std::abs(yawToExit) <= 22.0 && forward >= 350.0 &&
        FleetLanePoseFitsSlab(s.Rival, outgoing.Slab);
    ExitEvidence = physicallyEstablished ? ExitEvidence + dt : 0.0;
    if (ExitEvidence >= ExitConfirmSeconds - 1.0e-9)
    {
        const auto finished = RivalTurnHandoffDecision{
            {}, TurnHandoffStatus::Released, 1.0, progress, ExitEvidence};
        Reset();
        return finished;
    }

    const double localAimLimit = ForwardLimit(region, pivot, outgoing.Forward);
    const double requestedProgress = std::max(MinimumLocalAimCm,
        progress + 320.0);
    const double ahead = std::min({requestedProgress, MaximumLocalAimCm, localAimLimit});
    // While measured exit support accumulates, stop chasing the local
    // target if it is no longer comfortably farther ahead than the rival.
    if (physicallyEstablished && ahead - progress < MinimumAimAdvanceCm)
        return {{}, TurnHandoffStatus::ConfirmingExit, 0.52, progress, ExitEvidence};

    const double sideFromExit = Dot(fromGate, outgoing.Right);
    const double aimSide = std::clamp(sideFromExit * 0.25,
        -MaximumLateralAimCm, MaximumLateralAimCm);
    const CircuitPoint target{
        pivot.X + outgoing.Forward.X * ahead + outgoing.Right.X * aimSide,
        pivot.Y + outgoing.Forward.Y * ahead + outgoing.Right.Y * aimSide};
    // Both endpoints in the same eroded convex overlap certify the whole
    // straight center corridor against either authored asphalt edge.
    if (ahead - progress < MinimumAimAdvanceCm || !region.Contains(target) ||
        !FleetLanePoseFitsSlab({target, outgoing.Heading}, outgoing.Slab) ||
        CrossesAuthoredBarrier(center, target, radius))
    {
        Reset();
        return WithoutAim(TurnHandoffStatus::Unavailable);
    }
    if (PossiblePlayerContact(s, target, radius))
        return {{}, TurnHandoffStatus::TrafficBlocked, 1.0, progress, ExitEvidence};
    const double alignment = 1.0 - std::clamp(std::abs(yawToExit) / 90.0, 0.0, 1.0);
    return {target, TurnHandoffStatus::Guiding,
        0.28 + 0.24 * alignment, progress, ExitEvidence};
}
} // namespace latebrake
