"""v0.5.71 Results insight admission and actual Unreal source binding.

Pure source contracts are not licensed Unreal Engine compilation, cooked
assets, rendered Canvas pixel assertions, or installed device test evidence.
"""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
HUD = ROOT / "Source/Latebrake/Private/UI/LatebrakeRaceHUD.cpp"
STATS = ROOT / "Source/Latebrake/Public/Racing/RecentLapPaceStatistics.h"
SECTORS = ROOT / "Source/Latebrake/Public/Racing/BestSectorReview.h"
DRIVING = ROOT / "Source/Latebrake/Public/Racing/SampledDrivingReview.h"
CMAKE = ROOT / "Tests/Standalone/CMakeLists.txt"
TESTS = ROOT / "Tests/Standalone"


class ResultsInsightsBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.hud = HUD.read_text(encoding="utf-8")
        cls.stats = STATS.read_text(encoding="utf-8")
        cls.sectors = SECTORS.read_text(encoding="utf-8")
        cls.driving = DRIVING.read_text(encoding="utf-8")
        cls.cmake = CMAKE.read_text(encoding="utf-8")

    def test_real_results_menu_shows_grounded_sampled_data(self):
        for fragment in (
            '#include "Racing/RecentLapPaceStatistics.h"',
            '#include "Racing/BestSectorReview.h"',
            '#include "Racing/SampledDrivingReview.h"',
            "CalculateRecentLapPaceStatistics(Race)",
            "BuildBestSectorReview(Race)",
            "BuildSampledDrivingReview(",
            "Car->GetDrivingStats()",
            "PaceStatistics.SampleCount",
            "PaceStatistics.MedianSeconds",
            "PaceStatistics.PopulationDeviationSeconds",
            "PaceStatistics.ConsecutiveImprovements",
            "SectorReview.MixedBestSectorsSeconds",
            "SectorReview.SectorSeconds[Index]",
            "DriveReview.EstimatedDistanceKm",
            "DriveReview.BrakingPercent",
            "DriveReview.HighLateralSlipPercent",
            "MenuPager.Synchronize(Mode->GetMenuPage(), MenuDetails.Num()",
        ):
            self.assertIn(fragment, self.hud)
        self.assertLess(
            self.hud.index("CalculateRecentLapPaceStatistics(Race)"),
            self.hud.index("MenuPager.Synchronize("))
        self.assertLess(
            self.hud.index("BuildBestSectorReview(Race)"),
            self.hud.index("MenuPager.Synchronize("))
        self.assertIn("if (!bCompact)", self.hud)

    def test_speed_distribution_uses_accepted_samples(self):
        stats = (ROOT / "Source/Latebrake/Private/Racing/DrivingSessionStats.cpp").read_text(
            encoding="utf-8")
        guard = stats.index("if (!Coach.Observe(")
        rejected = stats.index("return false;", guard)
        distribution = stats.index("SpeedDistribution.Observe(")
        self.assertLess(guard, rejected)
        self.assertLess(rejected, distribution)
        self.assertIn("SpeedDistribution.Reset();", stats)
        self.assertIn("result.SpeedDistribution = stats.GetSpeedDistribution();", self.driving)
        for marker in ("Distribution.Valid", "Distribution.AverageSpeedKmH",
                       "Distribution.MedianBand", "Distribution.P90Band",
                       "Distribution.TotalSeconds"):
            self.assertIn(marker, self.hud)
        speed = (ROOT / "Source/Latebrake/Public/Racing/SampledSpeedDistribution.h").read_text(
            encoding="utf-8")
        for forbidden in ("PassCheckpoint(", "AddTimePenalty(", "SaveRecords("):
            self.assertNotIn(forbidden, speed)

    def test_fee_free_results_use_actual_retained_laps(self):
        clean = (ROOT / "Source/Latebrake/Public/Racing/CleanLapPaceReview.h").read_text(
            encoding="utf-8")
        for fragment in (
            "BuildRecentLapReview(race)", "review.CompletePenaltyAttribution",
            "lap.ActiveClockEvidence", "row.IncludedPenaltySeconds != 0.0",
            "previousWasClean = false;", "MedianAbsoluteDeviationSeconds",
        ):
            self.assertIn(fragment, clean)
        for forbidden in ("AddTimePenalty(", "PassCheckpoint(", "SaveRecords(",
                          "SetActorLocation(", "CareerAward("):
            self.assertNotIn(forbidden, clean)
        for fragment in (
            '#include "Racing/CleanLapPaceReview.h"',
            "BuildCleanLapPaceReview(Race)", "FEE-FREE LAPS: %d/%d RETAINED",
            "CleanPace.HasAdjacentComparison", "CleanPace.FastestLap",
        ):
            self.assertIn(fragment, self.hud)
        self.assertLess(self.hud.index("BuildCleanLapPaceReview(Race)"),
                        self.hud.index("MenuPager.Synchronize("))

    def test_all_policies_are_read_only_and_fail_closed(self):
        for src in (self.stats, self.sectors, self.driving):
            for forbidden in (
                "SetActorLocation", "PassCheckpoint(", "Advance(",
                "AddTimePenalty(", "SaveRecords(", "CareerAward(",
                "NewObject(", "FString", "UCLASS(", "PlayerController",
            ):
                self.assertNotIn(forbidden, src)
            self.assertIn("bool Valid = false;", src)
            self.assertIn("return result;", src)
        self.assertNotIn("std::sort(", self.stats)
        for frag in ("CanAwardFinishedRace(race)", "RecentTimedLaps::Capacity",
                     "for (int index = 1; index < count; ++index)",
                     "values[static_cast<std::size_t>(insert)] = current;",
                     "ConsecutiveImprovements"):
            self.assertIn(frag, self.stats)
        for frag in ("CanAwardFinishedRace(race)", "GetBestSectorSeconds(index)",
                     "GetTheoreticalBestLapSeconds()", "SectorSeconds{}"):
            self.assertIn(frag, self.sectors)
        for frag in ("std::isfinite(time)", "brakes > frames",
                     "HighLateralSlipPercent", "AcceptedFrames"):
            self.assertIn(frag, self.driving)

    def test_production_linked_cpp_targets_are_strict(self):
        for name, source, production in (
            ("RecentLapPaceStatistics", "RecentLapPaceStatisticsTests.cpp",
             "RaceProgress.cpp"),
            ("BestSectorReview", "BestSectorReviewTests.cpp",
             "RaceProgress.cpp"),
            ("SampledDrivingReview", "SampledDrivingReviewTests.cpp",
             "DrivingSessionStats.cpp"),
        ):
            with self.subTest(name=name):
                self.assertIn(f"add_test(NAME {name}", self.cmake)
                self.assertIn(source, self.cmake)
                self.assertIn(production, self.cmake)
                self.assertIn("/W4 /WX", self.cmake)
                self.assertIn("-Wpedantic -Werror", self.cmake)
                self.assertTrue((TESTS / source).is_file())


if __name__ == "__main__":
    unittest.main()
