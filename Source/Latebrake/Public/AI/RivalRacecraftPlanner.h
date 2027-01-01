#pragma once

#include "AI/RivalPilot.h"
#include "Vehicles/GripLimitedBraking.h"
#include "Vehicles/LateralGripBudget.h"

#include <cstdint>

namespace latebrake
{
enum class RivalRacecraftAction : std::uint8_t
{
    FailClosedBrake,
    StabilizeRecovery,
    BrakeForCorner,
    YieldForCollisionRisk,
    PrepareOvertakeLeft,
    PrepareOvertakeRight,
    HoldLine
};

struct RivalTrafficObservation final
{
    bool Present = false;
    double LongitudinalGapCm = 0.0;
    double OpponentLateralOffsetCm = 0.0;
    double OpponentForwardSpeedCmPerSecond = 0.0;
    double OpponentHalfWidthCm = 95.0;
};

struct RivalRacecraftFrame final
{
    double DeltaSeconds = 0.0;
    double ForwardCmPerSecond = 0.0;
    double LateralCmPerSecond = 0.0;
    double YawRateRadPerSecond = 0.0;
    double LateralOffsetCm = 0.0;
    double RoadHalfWidthCm = 550.0;
    double VehicleHalfWidthCm = 95.0;
    double DistanceToCornerCm = 5000.0;
    double CornerRadiusCm = 2400.0;
    double RoadGrade = 0.0;
    double SurfaceGripMultiplier = 1.0;
    double TireGripMultiplier = 1.0;
    double DamageGripMultiplier = 1.0;
    double BrakeHeatMultiplier = 1.0;
    bool ArcadeHandling = false;
    bool OnPavement = true;
    double PreferredApexOffsetCm = 0.0;
    RivalTrafficObservation Traffic{};
};

struct RivalRacecraftDecision final
{
    bool Valid = false;
    RivalRacecraftAction Action = RivalRacecraftAction::FailClosedBrake;
    PilotCommand Command{};
    double TargetLateralOffsetCm = 0.0;
    double TargetCornerSpeedCmPerSecond = 0.0;
    double EffectiveBrakeDecelCmPerSecondSquared = 0.0;
    double RequiredBrakingDistanceCm = 0.0;
    double TimeToCollisionSeconds = 0.0;
    bool OvertakePermitted = false;
    bool CollisionRiskDetected = false;
    bool TrackLimitClamped = false;
};

class RivalRacecraftPlanner final
{
public:
    static constexpr double GravityCmPerSecondSquared = 981.0;
    static constexpr double TrackLimitSafetyMarginCm = 45.0;
    static constexpr double OvertakeLateralClearanceCm = 75.0;
    static constexpr double BrakeReactionLeadSeconds = 0.14;
    static constexpr double MinimumSafeTimeToCollisionSeconds = 1.35;
    static constexpr double CriticalTimeToCollisionSeconds = 0.75;
    static constexpr double UnstableSlipRatioThreshold = 0.32;
    static constexpr double UnstableYawRateThresholdRadS = 1.85;
    static constexpr double RivalBrakeSafetyScale = 0.78;
    static constexpr double RivalLateralSafetyScale = 0.80;

    static RivalRacecraftDecision Plan(
        PilotCommand baseCommand,
        const RivalRacecraftFrame& frame) noexcept;
};
} // namespace latebrake
