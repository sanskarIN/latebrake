#include "AI/RivalRacecraftPlanner.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace latebrake
{
namespace
{
bool ValidBaseCommand(const PilotCommand& cmd) noexcept
{
    return std::isfinite(cmd.Throttle) &&
           cmd.Throttle >= 0.0 && cmd.Throttle <= 1.0 &&
           std::isfinite(cmd.Steering) &&
           std::abs(cmd.Steering) <= 1.0;
}

bool ValidFrame(const RivalRacecraftFrame& f) noexcept
{
    const bool coreOk =
        std::isfinite(f.DeltaSeconds) &&
        f.DeltaSeconds > 0.0 && f.DeltaSeconds <= MaxBrakeFrameSeconds &&
        std::isfinite(f.ForwardCmPerSecond) &&
        f.ForwardCmPerSecond >= 0.0 &&
        f.ForwardCmPerSecond <= MaximumBrakeSpeedCmPerSecond &&
        std::isfinite(f.LateralCmPerSecond) &&
        std::abs(f.LateralCmPerSecond) <= 15000.0 &&
        std::isfinite(f.YawRateRadPerSecond) &&
        std::abs(f.YawRateRadPerSecond) <= 30.0 &&
        std::isfinite(f.LateralOffsetCm) &&
        std::abs(f.LateralOffsetCm) <= 10000.0 &&
        std::isfinite(f.RoadHalfWidthCm) &&
        f.RoadHalfWidthCm >= 150.0 && f.RoadHalfWidthCm <= 5000.0 &&
        std::isfinite(f.VehicleHalfWidthCm) &&
        f.VehicleHalfWidthCm >= 40.0 && f.VehicleHalfWidthCm <= 300.0 &&
        std::isfinite(f.DistanceToCornerCm) &&
        f.DistanceToCornerCm >= 0.0 && f.DistanceToCornerCm <= 100000.0 &&
        std::isfinite(f.CornerRadiusCm) &&
        f.CornerRadiusCm >= 300.0 && f.CornerRadiusCm <= 100000.0 &&
        std::isfinite(f.RoadGrade) &&
        std::abs(f.RoadGrade) <= 0.35 &&
        std::isfinite(f.SurfaceGripMultiplier) &&
        f.SurfaceGripMultiplier >= 0.05 && f.SurfaceGripMultiplier <= 2.0 &&
        std::isfinite(f.TireGripMultiplier) &&
        f.TireGripMultiplier >= 0.05 && f.TireGripMultiplier <= 2.0 &&
        std::isfinite(f.DamageGripMultiplier) &&
        f.DamageGripMultiplier >= 0.05 && f.DamageGripMultiplier <= 2.0 &&
        std::isfinite(f.BrakeHeatMultiplier) &&
        f.BrakeHeatMultiplier >= 0.05 && f.BrakeHeatMultiplier <= 1.0 &&
        std::isfinite(f.PreferredApexOffsetCm) &&
        std::abs(f.PreferredApexOffsetCm) <= 10000.0;
    if (!coreOk)
    {
        return false;
    }
    if (f.Traffic.Present)
    {
        return std::isfinite(f.Traffic.LongitudinalGapCm) &&
               std::abs(f.Traffic.LongitudinalGapCm) <= 100000.0 &&
               std::isfinite(f.Traffic.OpponentLateralOffsetCm) &&
               std::abs(f.Traffic.OpponentLateralOffsetCm) <= 10000.0 &&
               std::isfinite(f.Traffic.OpponentForwardSpeedCmPerSecond) &&
               f.Traffic.OpponentForwardSpeedCmPerSecond >= -5000.0 &&
               f.Traffic.OpponentForwardSpeedCmPerSecond <= MaximumBrakeSpeedCmPerSecond &&
               std::isfinite(f.Traffic.OpponentHalfWidthCm) &&
               f.Traffic.OpponentHalfWidthCm >= 40.0 &&
               f.Traffic.OpponentHalfWidthCm <= 300.0;
    }
    return true;
}

double ClampToTrackLimits(double requestedOffset, double maxOffset, bool& clamped) noexcept
{
    if (requestedOffset > maxOffset)
    {
        clamped = true;
        return maxOffset;
    }
    if (requestedOffset < -maxOffset)
    {
        clamped = true;
        return -maxOffset;
    }
    return requestedOffset;
}
} // namespace

RivalRacecraftDecision RivalRacecraftPlanner::Plan(
    PilotCommand baseCommand,
    const RivalRacecraftFrame& frame) noexcept
{
    RivalRacecraftDecision out{};
    if (!ValidBaseCommand(baseCommand) || !ValidFrame(frame))
    {
        out.Valid = false;
        out.Action = RivalRacecraftAction::FailClosedBrake;
        out.Command = {0.0, 0.0, true, false};
        return out;
    }

    const double effectiveGrip = std::min(
        frame.SurfaceGripMultiplier * frame.TireGripMultiplier *
            frame.DamageGripMultiplier,
        1.0);
    const double nominalBrake = frame.ArcadeHandling
        ? ArcadeServiceBrakeDeceleration
        : SimulationServiceBrakeDeceleration;
    const double flatBrakeDecel =
        nominalBrake * effectiveGrip * frame.BrakeHeatMultiplier *
        RivalBrakeSafetyScale;

    const double clampedGrade = std::clamp(frame.RoadGrade, -0.20, 0.20);
    const double sinTheta =
        clampedGrade / std::sqrt(1.0 + clampedGrade * clampedGrade);
    const double gradeDelta = GravityCmPerSecondSquared * sinTheta;
    const double effectiveBrakeDecel = std::clamp(
        flatBrakeDecel + gradeDelta,
        std::max(120.0, flatBrakeDecel * 0.35),
        flatBrakeDecel * 1.15);

    const double nominalLateral = frame.ArcadeHandling
        ? ArcadeLateralAccelerationBudget
        : SimulationLateralAccelerationBudget;
    const double safeLateralAccel =
        nominalLateral * effectiveGrip * RivalLateralSafetyScale;
    const double targetCornerSpeed = std::sqrt(
        std::max(0.0, safeLateralAccel * frame.CornerRadiusCm));

    const double speed = frame.ForwardCmPerSecond;
    double requiredBrakeDist = 0.0;
    if (speed > targetCornerSpeed)
    {
        requiredBrakeDist =
            ((speed * speed) - (targetCornerSpeed * targetCornerSpeed)) /
                (2.0 * effectiveBrakeDecel) +
            speed * BrakeReactionLeadSeconds;
    }

    const double maxUsableOffset = std::max(
        0.0,
        frame.RoadHalfWidthCm - frame.VehicleHalfWidthCm -
            TrackLimitSafetyMarginCm);
    bool clamped = false;
    double plannedOffset = ClampToTrackLimits(
        frame.PreferredApexOffsetCm, maxUsableOffset, clamped);

    out.Valid = true;
    out.Command = baseCommand;
    out.TargetLateralOffsetCm = plannedOffset;
    out.TargetCornerSpeedCmPerSecond = targetCornerSpeed;
    out.EffectiveBrakeDecelCmPerSecondSquared = effectiveBrakeDecel;
    out.RequiredBrakingDistanceCm = requiredBrakeDist;
    out.TrackLimitClamped = clamped;

    const double slipRatio =
        std::abs(frame.LateralCmPerSecond) / std::max(speed, 400.0);
    const bool unstable =
        slipRatio > UnstableSlipRatioThreshold ||
        std::abs(frame.YawRateRadPerSecond) > UnstableYawRateThresholdRadS ||
        !frame.OnPavement;
    if (unstable)
    {
        out.Action = RivalRacecraftAction::StabilizeRecovery;
        const double centerError = -frame.LateralOffsetCm;
        const double gentleSteer = std::clamp(centerError / 350.0, -0.45, 0.45);
        out.TargetLateralOffsetCm = 0.0;
        out.Command.Steering = gentleSteer;
        out.Command.Throttle = std::min(baseCommand.Throttle, 0.25);
        if (speed > targetCornerSpeed &&
            frame.DistanceToCornerCm <= requiredBrakeDist * 1.15)
        {
            out.Command.Throttle = 0.0;
            out.Command.Brake = true;
        }
        return out;
    }

    bool collisionRisk = false;
    bool criticalCollision = false;
    bool overtakeLeftPossible = false;
    bool overtakeRightPossible = false;
    double leftLaneTarget = 0.0;
    double rightLaneTarget = 0.0;
    double ttc = std::numeric_limits<double>::infinity();

    if (frame.Traffic.Present && frame.Traffic.LongitudinalGapCm > 0.0)
    {
        const double closingSpeed =
            speed - frame.Traffic.OpponentForwardSpeedCmPerSecond;
        const double combinedHalfWidth =
            frame.VehicleHalfWidthCm + frame.Traffic.OpponentHalfWidthCm +
            OvertakeLateralClearanceCm;
        const double lateralSeparation =
            std::abs(frame.LateralOffsetCm - frame.Traffic.OpponentLateralOffsetCm);
        const bool sameCorridor = lateralSeparation < combinedHalfWidth;

        if (closingSpeed > 25.0)
        {
            ttc = frame.Traffic.LongitudinalGapCm / closingSpeed;
            if (sameCorridor && ttc <= MinimumSafeTimeToCollisionSeconds)
            {
                collisionRisk = true;
                criticalCollision = (ttc <= CriticalTimeToCollisionSeconds);
            }
        }

        const double candidateLeft =
            frame.Traffic.OpponentLateralOffsetCm - combinedHalfWidth;
        const double candidateRight =
            frame.Traffic.OpponentLateralOffsetCm + combinedHalfWidth;
        overtakeLeftPossible = (candidateLeft >= -maxUsableOffset);
        overtakeRightPossible = (candidateRight <= maxUsableOffset);
        leftLaneTarget = std::clamp(candidateLeft, -maxUsableOffset, maxUsableOffset);
        rightLaneTarget = std::clamp(candidateRight, -maxUsableOffset, maxUsableOffset);
    }

    out.TimeToCollisionSeconds = std::isfinite(ttc) ? ttc : 0.0;
    out.CollisionRiskDetected = collisionRisk;

    const bool inCornerBrakeZone =
        speed > targetCornerSpeed &&
        frame.DistanceToCornerCm <= requiredBrakeDist;
    const bool nearCornerBrakeZone =
        speed > targetCornerSpeed &&
        frame.DistanceToCornerCm <= requiredBrakeDist + 450.0;

    if (inCornerBrakeZone)
    {
        out.Action = RivalRacecraftAction::BrakeForCorner;
        out.Command.Throttle = 0.0;
        out.Command.Brake = true;
        return out;
    }

    if (collisionRisk)
    {
        if (!criticalCollision && !nearCornerBrakeZone &&
            (overtakeLeftPossible || overtakeRightPossible))
        {
            bool chooseLeft = false;
            if (overtakeLeftPossible && overtakeRightPossible)
            {
                chooseLeft =
                    std::abs(leftLaneTarget - frame.LateralOffsetCm) <=
                    std::abs(rightLaneTarget - frame.LateralOffsetCm);
            }
            else
            {
                chooseLeft = overtakeLeftPossible;
            }
            out.OvertakePermitted = true;
            out.TargetLateralOffsetCm = chooseLeft ? leftLaneTarget : rightLaneTarget;
            out.Action = chooseLeft
                ? RivalRacecraftAction::PrepareOvertakeLeft
                : RivalRacecraftAction::PrepareOvertakeRight;
            const double lateralDelta =
                out.TargetLateralOffsetCm - frame.LateralOffsetCm;
            out.Command.Steering = std::clamp(lateralDelta / 300.0, -0.65, 0.65);
            out.Command.Brake = false;
            return out;
        }

        out.Action = RivalRacecraftAction::YieldForCollisionRisk;
        out.Command.Throttle = 0.0;
        out.Command.Brake = true;
        return out;
    }

    out.Action = RivalRacecraftAction::HoldLine;
    if (nearCornerBrakeZone && !baseCommand.Brake)
    {
        out.Command.Throttle = std::min(baseCommand.Throttle, 0.35);
    }
    const double lineError = out.TargetLateralOffsetCm - frame.LateralOffsetCm;
    if (!baseCommand.Brake && std::abs(lineError) > 15.0)
    {
        const double steerBias = std::clamp(lineError / 400.0, -0.50, 0.50);
        out.Command.Steering = std::clamp(
            0.5 * baseCommand.Steering + 0.5 * steerBias, -1.0, 1.0);
    }
    return out;
}
} // namespace latebrake
