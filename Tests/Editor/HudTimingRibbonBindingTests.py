"""Source integration only; no Unreal build or pixel qualification."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]

class HudTimingRibbonBindingTests(unittest.TestCase):
    def test_ribbon_preserves_authoritative_fallback(self):
        hud = (ROOT / "Source/Latebrake/Private/UI/LatebrakeRaceHUD.cpp").read_text(encoding="utf-8")
        race_hud = hud.split("const auto Line = [&]", 1)[1]
        section = race_hud.split("bool bTimingRibbonDrawn = false;", 1)[1].split(
            "// Optional, clearly ESTIMATED automatic gearbox", 1)[0]
        for marker in (
            "CalculateHudTimingRibbon(", "SafeTextWidth", "VerticalPlan.SaveWarningY",
            "VerticalPlan.MaxTelemetryLines - DrawnTelemetryLines", "bCompact, bTouchHUD",
            "Mode->IsRaceStartGreen()", "Mode->IsFocusLossGuardActive()",
            "Mode->IsManualRacePauseActive()", "UGameplayStatics::IsGamePaused(this)",
            "!Race.IsFinished()", "TimingClock.Valid && TimingProgress.Valid",
            "MeasureHudTimingRibbon(", "GetTextSize(", "if (TextPlan.Valid)",
            "DrawnTelemetryLines += TimingRibbon.ReservedRows;", "TimingRibbon.NextY",
            "bTimingRibbonDrawn = true;", "if (!bTimingRibbonDrawn)",
            "LAP / GATE UNAVAILABLE", "ALL GATES COMPLETE", "TIME UNAVAILABLE",
        ):
            self.assertIn(marker, section)
        self.assertLess(section.index("if (TextPlan.Valid)"), section.index("DrawRect("))
        self.assertLess(section.index("DrawnTelemetryLines +="), section.index("bTimingRibbonDrawn = true;"))
        self.assertIn("ReadHudTimingClock(Race.GetElapsedSeconds())", race_hud)
        self.assertIn("bEssentialTiming, bCriticalTimingCommitted", race_hud)
        self.assertIn('Accent, true, true);', section)
        self.assertIn('bCriticalTimingCommitted = true;', section)
        self.assertIn("Race.GetCompletedLaps(), Race.GetRequiredLaps(), Race.GetNextCheckpoint()", race_hud)
        for forbidden in ("SaveRecords(", "EarnCredits(", "SetGamePaused(", "RegisterCheckpoint(", "RestartRace("):
            self.assertNotIn(forbidden, section)

    def test_portable_suite_registered(self):
        cmake = (ROOT / "Tests/Standalone/CMakeLists.txt").read_text(encoding="utf-8")
        for marker in ("HudTimingRibbonTests.cpp", "NAME HudTimingRibbon", "cxx_std_20", "/W4 /WX", "-Wpedantic -Werror"):
            self.assertIn(marker, cmake)

if __name__ == "__main__":
    unittest.main()
