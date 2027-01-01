#include "AI/RivalRacecraftPlanner.h"

#include <cmath>
#include <iostream>
#include <limits>
#include <string>

namespace
{
void Require(bool condition, const std::string& message)
{
    if (!condition)
    {
        std::cerr << "FAIL: " << message << "\n";
        std::exit(1);
    }
}

latebrake::RivalRacecraftFrame BaseFrame()
{
    latebrake::RivalRacecraftFrame f{};
    f.DeltaSeconds = 1.0 / 60.0;
    f.ForwardCmPerSecond = 2900.0;
    f.LateralCmPerSecond = 0.0;
    f.YawRateRadPerSecond = 0.0;
    f.LateralOffsetCm = 0.0;
    f.RoadHalfWidthCm = 550.0;
    f.VehicleHalfWidthCm = 95.0;
    f.DistanceToCornerCm = 6000.0;
    f.CornerRadiusCm = 2400.0;
    f.RoadGrade = 0.0;
    f.SurfaceGripMultiplier = 1.0;
    f.TireGripMultiplier = 1.0;
    f.DamageGripMultiplier = 1.0;
    f.BrakeHeatMultiplier = 1.0;
    f.ArcadeHandling = false;
    f.OnPavement = true;
    f.PreferredApexOffsetCm = 0.0;
    return f;
}

void TestGripAndGradeAwareBraking()
{
    const latebrake::PilotCommand cruise{1.0, 0.0, false, false};

    auto dry = BaseFrame();
    auto wet = BaseFrame();
    wet.SurfaceGripMultiplier = 0.65;
    wet.TireGripMultiplier = 0.85;

    const auto dryDec = latebrake::RivalRacecraftPlanner::Plan(cruise, dry);
    const auto wetDec = latebrake::RivalRacecraftPlanner::Plan(cruise, wet);
    Require(dryDec.Valid && wetDec.Valid, "dry and wet plans must be valid");
    Require(wetDec.TargetCornerSpeedCmPerSecond < dryDec.TargetCornerSpeedCmPerSecond,
            "lower grip must lower target corner apex speed");
    Require(wetDec.RequiredBrakingDistanceCm > dryDec.RequiredBrakingDistanceCm * 1.4,
            "lower grip must significantly extend required braking distance");

    auto downhill = BaseFrame();
    downhill.RoadGrade = -0.10;
    auto uphill = BaseFrame();
    uphill.RoadGrade = 0.10;
    const auto flatDec = latebrake::RivalRacecraftPlanner::Plan(cruise, dry);
    const auto downDec = latebrake::RivalRacecraftPlanner::Plan(cruise, downhill);
    const auto upDec = latebrake::RivalRacecraftPlanner::Plan(cruise, uphill);
    Require(downDec.EffectiveBrakeDecelCmPerSecondSquared <
            flatDec.EffectiveBrakeDecelCmPerSecondSquared,
            "downhill grade must reduce effective braking deceleration");
    Require(downDec.RequiredBrakingDistanceCm > flatDec.RequiredBrakingDistanceCm,
            "downhill grade must extend braking distance");
    Require(upDec.RequiredBrakingDistanceCm < flatDec.RequiredBrakingDistanceCm,
            "uphill grade must shorten braking distance");

    auto brakingPoint = BaseFrame();
    brakingPoint.DistanceToCornerCm = flatDec.RequiredBrakingDistanceCm - 50.0;
    const auto brakeDec = latebrake::RivalRacecraftPlanner::Plan(cruise, brakingPoint);
    Require(brakeDec.Action == latebrake::RivalRacecraftAction::BrakeForCorner &&
            brakeDec.Command.Brake && brakeDec.Command.Throttle == 0.0,
            "crossing braking point must command BrakeForCorner with zero throttle");
}

void TestTrackLimitClamping()
{
    const latebrake::PilotCommand cruise{1.0, 0.0, false, false};
    auto f = BaseFrame();
    f.PreferredApexOffsetCm = 700.0;
    const auto dec = latebrake::RivalRacecraftPlanner::Plan(cruise, f);
    const double expectedMax =
        f.RoadHalfWidthCm - f.VehicleHalfWidthCm -
        latebrake::RivalRacecraftPlanner::TrackLimitSafetyMarginCm;
    Require(dec.Valid && dec.TrackLimitClamped, "excessive apex offset must be clamped");
    Require(std::abs(dec.TargetLateralOffsetCm - expectedMax) < 1.0e-6,
            "target lateral offset must stay inside track limits minus margin");
}

void TestOvertakeAndCollisionRisk()
{
    const latebrake::PilotCommand cruise{1.0, 0.0, false, false};

    auto safePass = BaseFrame();
    safePass.DistanceToCornerCm = 8000.0;
    safePass.Traffic.Present = true;
    safePass.Traffic.LongitudinalGapCm = 1100.0;
    safePass.Traffic.OpponentForwardSpeedCmPerSecond = 1900.0;
    safePass.Traffic.OpponentLateralOffsetCm = 120.0;
    const auto passDec = latebrake::RivalRacecraftPlanner::Plan(cruise, safePass);
    Require(passDec.Valid && passDec.CollisionRiskDetected && passDec.OvertakePermitted,
            "safe straight closing gap with free left lane must permit overtake");
    Require(passDec.Action == latebrake::RivalRacecraftAction::PrepareOvertakeLeft,
            "rival should choose the open left passing lane");
    Require(passDec.TargetLateralOffsetCm < safePass.Traffic.OpponentLateralOffsetCm - 200.0,
            "planned passing lane must maintain lateral clearance");

    auto cornerApproach = safePass;
    cornerApproach.DistanceToCornerCm = passDec.RequiredBrakingDistanceCm + 200.0;
    const auto yieldDec = latebrake::RivalRacecraftPlanner::Plan(cruise, cornerApproach);
    Require(yieldDec.Valid && !yieldDec.OvertakePermitted &&
            yieldDec.Action == latebrake::RivalRacecraftAction::YieldForCollisionRisk &&
            yieldDec.Command.Brake,
            "overtake must be vetoed near corner braking zone in favor of yielding");

    auto critical = safePass;
    critical.Traffic.LongitudinalGapCm = 500.0;
    const auto critDec = latebrake::RivalRacecraftPlanner::Plan(cruise, critical);
    Require(critDec.Valid && !critDec.OvertakePermitted &&
            critDec.Action == latebrake::RivalRacecraftAction::YieldForCollisionRisk &&
            critDec.Command.Brake,
            "critical TTC must trigger immediate collision-risk braking");
}

void TestUnstableRecoveryAndFailClosed()
{
    const latebrake::PilotCommand cruise{1.0, 0.2, false, false};

    auto spinning = BaseFrame();
    spinning.YawRateRadPerSecond = 2.4;
    spinning.LateralOffsetCm = 220.0;
    const auto stabDec = latebrake::RivalRacecraftPlanner::Plan(cruise, spinning);
    Require(stabDec.Valid &&
            stabDec.Action == latebrake::RivalRacecraftAction::StabilizeRecovery &&
            stabDec.Command.Throttle <= 0.25 && !stabDec.OvertakePermitted,
            "excessive yaw rate must trigger StabilizeRecovery");

    auto bad = BaseFrame();
    bad.ForwardCmPerSecond = std::numeric_limits<double>::quiet_NaN();
    const auto failDec = latebrake::RivalRacecraftPlanner::Plan(cruise, bad);
    Require(!failDec.Valid &&
            failDec.Action == latebrake::RivalRacecraftAction::FailClosedBrake &&
            failDec.Command.Brake && failDec.Command.Throttle == 0.0,
            "NaN input must fail closed with safe brake command");
}
} // namespace

int main()
{
    TestGripAndGradeAwareBraking();
    TestTrackLimitClamping();
    TestOvertakeAndCollisionRisk();
    TestUnstableRecoveryAndFailClosed();
    return 0;
}
