#include "AI/RivalFinishClearance.h"

#include "AI/FleetLineAim.h"
#include "AI/RivalRouteProgress.h"
#include "Track/PlanarFootprintSweep.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
constexpr double MaximumCoastSpeedCmS = 800.0;
constexpr double MinimumForwardSpeedCmS = 260.0;
constexpr double MaximumLateralSpeedCmS = 90.0;
constexpr double ReactionReserveSeconds = 0.10;
constexpr double ExtraAsphaltMarginCm = 55.0;
constexpr double MaximumFirstProgressCm = 150.0;
constexpr double MaximumPlayerClosingHorizonSeconds = 1.30;
constexpr double MinimumClosingSpeedCmS = 180.0;
constexpr double MinimumPlayerBumperGapCm = 80.0;
constexpr double MaximumPlayerBumperGapCm = 1200.0;

double Dot(CircuitPoint p, CircuitPoint axis) noexcept
{
    return p.X * axis.X + p.Y * axis.Y;
}

bool ValidVelocity(CircuitPoint velocity, double maximum) noexcept
{
    return std::isfinite(velocity.X) && std::isfinite(velocity.Y) &&
        std::hypot(velocity.X, velocity.Y) <= maximum;
}

bool WithinAsphalt(CircuitPoint point, const CircuitCollisionBlock& slab,
                   double paddedRadius) noexcept
{
    return std::abs(point.X - slab.Center.X) + paddedRadius <= slab.ScaleX * 50.0 &&
        std::abs(point.Y - slab.Center.Y) + paddedRadius <= slab.ScaleY * 50.0;
}

bool AuthoredRunoffClear(CircuitPoint start, CircuitPoint end,
                         double radius) noexcept
{
    const CircuitPoint delta{end.X - start.X, end.Y - start.Y};
    for (int i = 0; i < CircuitCollisionBlockCount; ++i)
    {
        const auto block = PlannedCollisionBlock(i);
        if (!IsValidCollisionBlock(block)) return false;
        if (block.Style != CollisionBlockStyle::Barrier) continue;
        const auto x = SolveFootprintAxisWindow(start.X - block.Center.X,
            delta.X, block.ScaleX * 50.0 + radius, 1.0);
        const auto y = SolveFootprintAxisWindow(start.Y - block.Center.Y,
            delta.Y, block.ScaleY * 50.0 + radius, 1.0);
        if (!x.Valid || !y.Valid ||
            (x.Intersects && y.Intersects &&
             std::max(x.EntrySeconds, y.EntrySeconds) <= std::min(x.ExitSeconds, y.ExitSeconds)))
            return false;
    }
    return true;
}
} // namespace

void RivalFinishClearance::Reset() noexcept
{
    *this = {};
}

void RivalFinishClearance::BeginAtVerifiedFinish(int gate) noexcept
{
    Reset();
    if (IsCircuitGate(gate)) Gate = gate;
}

RivalFinishClearanceDecision RivalFinishClearance::Observe(
    const RivalFinishClearanceSample& s) noexcept
{
    const auto halt = [&](RivalFinishClearanceStatus report,
        double progress = 0.0, double stopReserve = 0.0) noexcept
    {
        Reset();
        return RivalFinishClearanceDecision{report, true, progress, stopReserve};
    };
    if (!s.Simulation) return halt(RivalFinishClearanceStatus::Legacy);
    if (!Active()) return {RivalFinishClearanceStatus::Inactive, true, 0.0, 0.0};
    if (!s.RaceStillOpen || !s.RivalOwnRouteComplete)
        return halt(RivalFinishClearanceStatus::RaceClosed);
    if (!s.PavedPhysicsReady || !s.PlayerReady || s.PlayerActor == 0 ||
        !RivalRouteProgress::HasQualifiedFrameTime(s.FrameSeconds) ||
        !std::isfinite(s.MeasuredDecelerationCmS2) ||
        s.MeasuredDecelerationCmS2 < 1.0 || s.MeasuredDecelerationCmS2 > 3000.0 ||
        !ValidVelocity(s.RivalVelocity, MaximumCoastSpeedCmS) ||
        !ValidVelocity(s.PlayerVelocity, 10000.0) ||
        !IsValidStartGridPose(s.Rival) || !IsValidStartGridPose(s.Player))
        return halt(RivalFinishClearanceStatus::Unavailable);

    const auto straight = DescribeFleetIncomingStraight(Gate);
    const auto slab = PlannedCollisionBlock(straight.Slab);
    const double progress = FleetLaneAlong(straight, s.Rival.Position);
    const double forward = Dot(s.RivalVelocity, straight.Forward);
    const double selfYaw = std::remainder(s.Rival.HeadingDegrees - straight.Heading, 360.0);
    const double playerYaw = std::remainder(s.Player.HeadingDegrees - straight.Heading, 360.0);
    if (!IsValidCollisionBlock(slab) || slab.Style != CollisionBlockStyle::Asphalt ||
        progress < 0.0 || (!HasBaseline && progress > MaximumFirstProgressCm) ||
        forward < MinimumForwardSpeedCmS || std::abs(selfYaw) > 10.0 ||
        std::abs(playerYaw) > 25.0 ||
        std::abs(Dot(s.RivalVelocity, straight.Right)) > MaximumLateralSpeedCmS ||
        !FleetLanePoseFitsSlab(s.Rival, straight.Slab) ||
        !FleetLanePoseFitsSlab(s.Player, straight.Slab))
        return halt(RivalFinishClearanceStatus::CorridorUnavailable, progress);

    if (HasBaseline)
    {
        const double dt = s.FrameSeconds;
        const double dx = s.Rival.Position.X - PriorCenter.X -
            0.5 * dt * (s.RivalVelocity.X + PriorVelocity.X);
        const double dy = s.Rival.Position.Y - PriorCenter.Y -
            0.5 * dt * (s.RivalVelocity.Y + PriorVelocity.Y);
        if (s.RivalPlacement != RivalPlacement || s.PlayerActor != PlayerActor ||
            s.PlayerPlacement != PlayerPlacement || std::hypot(dx, dy) > 20.0)
            return halt(RivalFinishClearanceStatus::Unavailable, progress);
    }
    RivalPlacement = s.RivalPlacement;
    PlayerActor = s.PlayerActor;
    PlayerPlacement = s.PlayerPlacement;
    PriorCenter = s.Rival.Position;
    PriorVelocity = s.RivalVelocity;
    HasBaseline = true;

    if (progress >= ClearPlaneProgressCm)
        return halt(RivalFinishClearanceStatus::Cleared, progress);
    Elapsed += s.FrameSeconds;
    if (Elapsed >= MaximumCoastSeconds - 1.0e-9)
        return halt(RivalFinishClearanceStatus::Expired, progress);

    // Only after an observed same-lane closing player. Adjacent, already
    // passed or slow cars never relax the ordinary finish brake.
    const double playerStation = FleetLaneAlong(straight, s.Player.Position);
    const double side = FleetLaneLateral(straight, s.Rival.Position);
    const double playerSide = FleetLaneLateral(straight, s.Player.Position);
    const double closing = Dot(s.PlayerVelocity, straight.Forward) - forward;
    const auto selfBox = MakeStartGridRect(s.Rival);
    const auto playerBox = MakeStartGridRect(s.Player);
    const double longitudinalFootprints =
        StartGridProjectionRadius(selfBox, straight.Forward.X, straight.Forward.Y) +
        StartGridProjectionRadius(playerBox, straight.Forward.X, straight.Forward.Y);
    const double gap = progress - playerStation - longitudinalFootprints;
    if (playerStation > 0.0 || std::abs(side - playerSide) > 220.0 ||
        closing < MinimumClosingSpeedCmS || gap < MinimumPlayerBumperGapCm ||
        gap > MaximumPlayerBumperGapCm || gap / closing > MaximumPlayerClosingHorizonSeconds)
        return halt(RivalFinishClearanceStatus::NoClosingPlayer, progress);

    // Coast neither beyond the legal asphalt nor into an authored barrier.
    // Reserve the existing measured brake distance after the last intended
    // neutral tick; the virtual stop guarantee is explicitly not physical.
    const double v = std::hypot(s.RivalVelocity.X, s.RivalVelocity.Y);
    const double stopping = v * ReactionReserveSeconds +
        v * v / (2.0 * s.MeasuredDecelerationCmS2);
    const double intendedTravel = std::max(ClearPlaneProgressCm - progress,
        forward * s.FrameSeconds);
    const double naiveTravel = intendedTravel + stopping;
    const CircuitPoint end{s.Rival.Position.X + s.RivalVelocity.X * naiveTravel / forward,
                           s.Rival.Position.Y + s.RivalVelocity.Y * naiveTravel / forward};
    const double padded = std::hypot(GridPaddedHalfLengthCm, GridPaddedHalfWidthCm)
        + ExtraAsphaltMarginCm;
    if (!WithinAsphalt(s.Rival.Position, slab, padded) ||
        !WithinAsphalt(end, slab, padded) ||
        !AuthoredRunoffClear(s.Rival.Position, end, padded))
        return halt(RivalFinishClearanceStatus::InsufficientStoppingRunway, progress, stopping);

    return {RivalFinishClearanceStatus::Coasting, false, progress, stopping};
}
} // namespace latebrake
