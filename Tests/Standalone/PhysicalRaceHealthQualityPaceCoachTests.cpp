#include "PhysicalRaceTelemetryTestFixtures.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>

using namespace latebrake::racecraft::telemetry;
using namespace latebrake::racecraft::telemetry::test;

static void SettingsValidation()
{
    HealthSettings health;
    Require(ValidHealthSettings(health),
            "default health settings valid");
    auto badHealth = health;
    badHealth.DegradedConfidence = health.WatchConfidence + 0.01;
    Require(!ValidHealthSettings(badHealth),
            "degraded confidence threshold cannot exceed watch threshold");
    badHealth = health;
    badHealth.DegradedFrameJitterSeconds = health.WatchFrameJitterSeconds * 0.5;
    Require(!ValidHealthSettings(badHealth),
            "frame jitter health thresholds remain ordered");
    badHealth = health;
    badHealth.RoadEdgeFractionDegraded = 1.1;
    Require(!ValidHealthSettings(badHealth),
            "road-edge degraded fraction stays normalized");

    ConsistencySettings consistency;
    Require(ValidConsistencySettings(consistency),
            "default consistency settings valid");
    auto badConsistency = consistency;
    badConsistency.MinimumFrames = 2;
    Require(!ValidConsistencySettings(badConsistency),
            "consistency requires temporal history");
    badConsistency = consistency;
    badConsistency.SteeringDeltaPoor = consistency.SteeringDeltaWatch * 0.5;
    Require(!ValidConsistencySettings(badConsistency),
            "consistency steering thresholds remain ordered");

    PaceTrendSettings pace;
    Require(ValidPaceTrendSettings(pace),
            "default pace settings valid");
    auto badPace = pace;
    badPace.MinimumFrames = 5;
    Require(!ValidPaceTrendSettings(badPace),
            "pace trend requires enough samples for thirds");
    badPace = pace;
    badPace.MildTrendSpeedDeltaCmS = pace.StrongTrendSpeedDeltaCmS + 1.0;
    Require(!ValidPaceTrendSettings(badPace),
            "mild pace threshold cannot exceed strong threshold");

    TelemetryQualitySettings quality;
    Require(ValidTelemetryQualitySettings(quality),
            "default quality settings valid");
    auto badQuality = quality;
    badQuality.GoodConfidence = quality.ExcellentConfidence + 0.01;
    Require(!ValidTelemetryQualitySettings(badQuality),
            "quality confidence thresholds remain ordered");
    badQuality = quality;
    badQuality.MaximumMarginalFrameJitterSeconds =
        quality.MaximumGoodFrameJitterSeconds * 0.5;
    Require(!ValidTelemetryQualitySettings(badQuality),
            "quality jitter thresholds remain ordered");

    CoachSettings coach;
    Require(ValidCoachSettings(coach),
            "default coach settings valid");
    auto badCoach = coach;
    badCoach.ImportantTimeToContactSeconds =
        coach.UrgentTimeToContactSeconds * 0.5;
    Require(!ValidCoachSettings(badCoach),
            "coach urgency thresholds remain ordered");
    badCoach = coach;
    badCoach.MinimumConfidence = 1.1;
    Require(!ValidCoachSettings(badCoach),
            "coach confidence remains normalized");
}

static void HealthyStableSession()
{
    auto history = BuildStableHistory(40);
    const auto window = history.WholeWindow();
    Require(window.Valid && window.FrameCount == 40,
            "stable health window contains all frames");

    const auto health = AnalyzeSessionHealth(history, window);
    Require(health.Valid,
            "stable physical session health valid");
    Require(health.Level == HealthLevel::Healthy,
            "smooth high-confidence source remains healthy");
    Require(health.MinimumConfidence > 0.99,
            "stable source retains full confidence");
    Require(health.ObserverReadOnly,
            "health observer never modifies race state");
    Require(health.Frames == 40,
            "health summary consumes complete window");

    for (int slot = 0; slot < FleetSize; ++slot)
    {
        const auto car = AnalyzeCarHealth(history, slot, window);
        Require(car.Valid,
                "per-car stable health valid");
        Require(car.Level == HealthLevel::Healthy,
                "stable car remains healthy");
        Require(car.OriginalPhysicsOnly,
                "health summary is bound to original physics");
        Require(car.MinimumConfidence > 0.99,
                "stable car confidence remains high");
    }

    const auto consistency = AnalyzeFleetConsistency(history, window);
    Require(consistency.Valid,
            "stable fleet consistency valid");
    Require(consistency.WorstGrade == ConsistencyGrade::Excellent ||
            consistency.WorstGrade == ConsistencyGrade::Stable,
            "smooth controls receive strong consistency grade");
    Require(consistency.ObserverReadOnly,
            "consistency analysis is read-only");
    Require(consistency.MeanSpeedCoefficientOfVariation < 0.05,
            "constant vehicle speeds remain statistically stable");
}

static PhysicalRaceTelemetryHistory BuildLowConfidenceHistory()
{
    PhysicalRaceTelemetryHistory history;
    Require(history.Configure({}),
            "low-confidence history configures");
    auto frame = MakeFrame();
    SetConfidence(frame, 0.85);
    Require(history.Append(frame) == HistoryFault::None,
            "0.85 confidence remains above source acceptance threshold");
    for (int tick = 1; tick < 20; ++tick)
    {
        Advance(frame);
        SetConfidence(frame, 0.85);
        Require(history.Append(frame) == HistoryFault::None,
                "continuous lower-confidence frame accepted");
    }
    return history;
}

static void ConfidenceHealthAndQuality()
{
    auto history = BuildLowConfidenceHistory();
    const auto window = history.WholeWindow();
    const auto health = AnalyzeSessionHealth(history, window);
    Require(health.Valid,
            "low confidence session still yields health report");
    Require(health.Level == HealthLevel::Watch ||
            health.Level == HealthLevel::Degraded,
            "confidence loss degrades session health");
    Require(HasHealthReason(health.Reasons, HealthReason::LowConfidence),
            "health report names low confidence reason");

    const auto quality = AnalyzeSessionTelemetryQuality(history, window);
    Require(quality.Valid,
            "accepted lower-confidence source has quality report");
    Require(quality.Level == TelemetryQualityLevel::Good ||
            quality.Level == TelemetryQualityLevel::Marginal,
            "quality score reflects confidence reduction");
    Require(HasTelemetryQualityReason(
                quality.Reasons,
                TelemetryQualityReason::LowConfidence),
            "quality report names confidence reason");
    Require(quality.MinimumConfidence > 0.84 &&
            quality.MinimumConfidence < 0.86,
            "quality report preserves measured minimum confidence");
    Require(quality.ObserverReadOnly,
            "quality scoring cannot affect game state");

    for (const auto& car : quality.Cars)
    {
        Require(car.Valid,
                "each lower-confidence car still has valid quality record");
        Require(car.Score < 100.0,
                "lower confidence reduces quality score");
        Require(car.OriginalPhysicsOnly,
                "quality report stays tied to original physical source");
    }
}

static PhysicalRaceTelemetryHistory BuildAccelerationHistory(double acceleration)
{
    PhysicalRaceTelemetryHistory history;
    Require(history.Configure({}),
            "acceleration history configures");
    auto frame = MakeFrame();
    Require(history.Append(frame) == HistoryFault::None,
            "acceleration history baseline accepted");
    for (int tick = 1; tick < 16; ++tick)
    {
        AdvanceWithAcceleration(frame, 0, acceleration);
        Require(history.Append(frame) == HistoryFault::None,
                "bounded acceleration frame accepted");
    }
    return history;
}

static void AccelerationAndHeadingHealth()
{
    {
        auto history = BuildAccelerationHistory(7000.0);
        const auto window = history.WholeWindow();
        const auto car = AnalyzeCarHealth(history, 0, window);
        Require(car.Valid,
                "high but accepted acceleration health valid");
        Require(car.Level == HealthLevel::Watch ||
                car.Level == HealthLevel::Degraded,
                "high acceleration raises health level");
        Require(HasHealthReason(car.Reasons, HealthReason::HighAcceleration),
                "health report identifies acceleration reason");
        const auto quality = AnalyzeCarTelemetryQuality(history, 0, window);
        Require(quality.Valid,
                "high acceleration quality report valid");
        Require(HasTelemetryQualityReason(
                    quality.Reasons,
                    TelemetryQualityReason::HighAcceleration),
                "quality report identifies acceleration reason");
    }
    {
        PhysicalRaceTelemetryHistory history;
        TelemetrySettings telemetry;
        telemetry.MaximumVehicleAccelerationCmS2 = 30000.0;
        Require(history.Configure(telemetry),
                "heading history configures with vector-acceleration allowance");
        auto frame = MakeFrame();
        Require(history.Append(frame) == HistoryFault::None,
                "heading baseline accepted");
        for (int tick = 1; tick < 16; ++tick)
        {
            AdvanceWithHeading(frame, 0, 6.5);
            Require(history.Append(frame) == HistoryFault::None,
                    "bounded high yaw-rate frame accepted");
        }
        const auto car = AnalyzeCarHealth(history, 0, history.WholeWindow());
        Require(car.Valid,
                "heading health result valid");
        Require(HasHealthReason(car.Reasons, HealthReason::HighHeadingRate),
                "health report identifies heading-rate stress");
        const auto quality = AnalyzeCarTelemetryQuality(
            history, 0, history.WholeWindow());
        Require(quality.Valid,
                "heading quality result valid");
        Require(HasTelemetryQualityReason(
                    quality.Reasons,
                    TelemetryQualityReason::HighHeadingRate),
                "quality report identifies heading-rate stress");
    }
}

static void SteeringOscillationHealthAndConsistency()
{
    PhysicalRaceTelemetryHistory history;
    Require(history.Configure({}),
            "oscillation history configures");
    auto frame = MakeFrame();
    SetSteeringWave(frame, 0);
    Require(history.Append(frame) == HistoryFault::None,
            "oscillation baseline accepted");
    for (int tick = 1; tick < 30; ++tick)
    {
        Advance(frame);
        SetSteeringWave(frame, tick);
        Require(history.Append(frame) == HistoryFault::None,
                "alternating steering source frame accepted");
    }
    const auto window = history.WholeWindow();
    const auto health = AnalyzeCarHealth(history, 0, window);
    Require(health.Valid,
            "oscillation health result valid");
    Require(HasHealthReason(
                health.Reasons,
                HealthReason::HighControlOscillation),
            "health identifies repeated steering reversals");

    const auto consistency = AnalyzeCarConsistency(history, 0, window);
    Require(consistency.Valid,
            "oscillation consistency result valid");
    Require(consistency.MeanSteeringDelta > 0.5,
            "alternating steering creates large mean steering delta");
    Require(consistency.MaximumSteeringDelta > 1.0,
            "alternating steering records peak control delta");
    Require(consistency.Grade == ConsistencyGrade::Poor ||
            consistency.Grade == ConsistencyGrade::Variable,
            "oscillating control receives weaker consistency grade");
}

static void PaceTrendStableFleet()
{
    auto history = BuildStableHistory(36);
    const auto window = history.WholeWindow();
    const auto fleet = AnalyzeFleetPaceTrend(history, window);
    Require(fleet.Valid,
            "stable fleet pace trend valid");
    Require(fleet.StableCars >= 4,
            "constant-speed fleet is mostly stable");
    Require(std::abs(fleet.MeanFleetTrendCmS) < 50.0,
            "constant-speed fleet has near-zero pace trend");
    Require(fleet.FastestMeanSpeedSlot == 0,
            "fixture fastest physical slot identified");
    Require(fleet.OfficialClassificationUntouched &&
            fleet.VehicleControlsUntouched,
            "pace trend is diagnostic only");

    for (int slot = 0; slot < FleetSize; ++slot)
    {
        const auto trend = AnalyzeCarPaceTrend(history, slot, window);
        Require(trend.Valid,
                "per-car stable pace trend valid");
        Require(trend.WholeWindowMeanSpeedCmS > 0.0,
                "pace trend keeps measured speed");
        Require(trend.WholeWindowTrackProgressCm > 0.0,
                "pace trend keeps measured progress");
        Require(trend.OriginalPhysicsOnly,
                "pace trend uses original physics only");
    }
}

static void PaceImprovementAndWeakening()
{
    PhysicalRaceTelemetryHistory history;
    Require(history.Configure({}),
            "pace-change history configures");
    auto frame = MakeFrame();
    Require(history.Append(frame) == HistoryFault::None,
            "pace-change baseline accepted");
    for (int tick = 1; tick < 30; ++tick)
    {
        if (tick < 10)
        {
            Advance(frame);
        }
        else if (tick < 20)
        {
            AdvanceWithAcceleration(frame, 0, 3500.0);
            frame.Cars[1].VelocityCmS.X = std::max(
                1200.0,
                frame.Cars[1].VelocityCmS.X - 350.0);
        }
        else
        {
            Advance(frame);
        }
        Require(history.Append(frame) == HistoryFault::None,
                "pace-change source remains continuous");
    }
    const auto fleet = AnalyzeFleetPaceTrend(history, history.WholeWindow());
    Require(fleet.Valid,
            "pace-changing fleet trend valid");
    Require(fleet.Cars[0].Direction == PaceTrendDirection::Stronger ||
            fleet.Cars[0].Direction == PaceTrendDirection::SlightlyStronger,
            "accelerating slot trends stronger");
    Require(fleet.Cars[1].Direction == PaceTrendDirection::Weaker ||
            fleet.Cars[1].Direction == PaceTrendDirection::SlightlyWeaker,
            "slowing slot trends weaker");
    Require(fleet.LargestImprovementSlot == 0,
            "pace trend identifies strongest improvement");
    Require(fleet.LargestDropSlot == 1,
            "pace trend identifies strongest decline");
}

static void CoachTrafficAndReadOnlyContract()
{
    {
        const auto reviewed = ReviewFrame(MakeFollowingRiskFrame());
        Require(reviewed.Valid,
                "coach following-risk fixture valid");
        const auto coach = BuildDriverCoachSnapshot(reviewed, 0);
        Require(coach.Valid && coach.CueCount > 0,
                "coach produces source-qualified cues");
        Require(coach.NearestTrafficDistanceCm < 2000.0,
                "coach measures nearby physical traffic");
        Require(coach.ReadOnlyAdvice,
                "coach output remains read-only");
        bool sawTraffic = false;
        for (int index = 0; index < coach.CueCount; ++index)
        {
            const auto& cue = coach.Cues[static_cast<std::size_t>(index)];
            Require(cue.Valid,
                    "coach emits valid cue");
            Require(!cue.SuggestedThrottleChange &&
                    !cue.SuggestedBrakeChange &&
                    !cue.SuggestedSteeringChange &&
                    !cue.OfficialPenaltySuggested,
                    "coach cue never becomes control or penalty command");
            sawTraffic = sawTraffic || cue.OtherActor != 0;
        }
        Require(sawTraffic,
                "coach references actual nearby actor when traffic exists");
    }
    {
        auto frame = MakeFrame();
        KeepOtherCarsFar(frame, 0, 1);
        SetCarPose(frame, 0, 0.0, 1750.0, 3000.0);
        SetCarPose(frame, 1, 4000.0, 0.0, 3000.0);
        const auto reviewed = ReviewFrame(frame);
        Require(reviewed.Valid,
                "road-edge coach fixture valid");
        const auto coach = BuildDriverCoachSnapshot(reviewed, 0);
        Require(coach.Valid,
                "road-edge coach result valid");
        bool sawEdge = false;
        for (int index = 0; index < coach.CueCount; ++index)
        {
            sawEdge = sawEdge ||
                coach.Cues[static_cast<std::size_t>(index)].Topic ==
                    CoachTopic::RoadEdge;
        }
        Require(sawEdge,
                "coach reports high lateral road-edge exposure");
    }
}

static void QualityWindowBoundaries()
{
    PhysicalRaceTelemetryHistory history;
    Require(history.Configure({}),
            "quality boundary history configures");
    auto frame = MakeFrame();
    Require(history.Append(frame) == HistoryFault::None,
            "quality boundary first frame accepted");
    for (int tick = 1; tick < 7; ++tick)
    {
        Advance(frame);
        Require(history.Append(frame) == HistoryFault::None,
                "short quality history frame accepted");
    }
    const auto shortQuality = AnalyzeSessionTelemetryQuality(
        history, history.WholeWindow());
    Require(!shortQuality.Valid,
            "quality refuses undersized temporal window");

    Advance(frame);
    Require(history.Append(frame) == HistoryFault::None,
            "eighth quality frame accepted");
    const auto quality = AnalyzeSessionTelemetryQuality(
        history, history.WholeWindow());
    Require(quality.Valid,
            "quality accepts minimum complete window");
    Require(quality.StableRoster && quality.ContinuousFrames,
            "quality certifies roster and frame continuity");
    Require(quality.OriginalPhysicsOnly,
            "quality certifies original physical source");
    Require(quality.MeanScore >= quality.MinimumScore,
            "quality mean score is not below minimum");
}

int main()
{
    SettingsValidation();
    HealthyStableSession();
    ConfidenceHealthAndQuality();
    AccelerationAndHeadingHealth();
    SteeringOscillationHealthAndConsistency();
    PaceTrendStableFleet();
    PaceImprovementAndWeakening();
    CoachTrafficAndReadOnlyContract();
    QualityWindowBoundaries();
    std::cout << "PhysicalRaceHealthQualityPaceCoach OK\n";
}
