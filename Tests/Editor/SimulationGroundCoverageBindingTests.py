"""Check the live HUD, read-only integration and scope of ground telemetry."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2] / "Source/Latebrake"


class SimulationGroundCoverageBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.hud = (ROOT / "Private/UI/LatebrakeRaceHUD.cpp").read_text(encoding="utf-8")
        cls.header = (ROOT / "Public/UI/LatebrakeRaceHUD.h").read_text(encoding="utf-8")
        cls.draw = cls.hud.split("void ALatebrakeRaceHUD::DrawHUD()", 1)[1]

    def test_source_is_the_real_player_probe_summary_at_race_time(self):
        start = self.draw.index("const bool bSimulationGroundEligible")
        stop = self.draw.index("SimulationGround.Observe(", start)
        contract = self.draw[start:stop]
        for token in (
            "!bCompact", "ELatebrakeHandlingMode::SimulationInspired",
            "Mode->IsCircuitReadyForGameplay()", "Mode->IsRestartPlacementReady()",
            "Mode->IsRaceStartGreen()", "!Mode->IsMenuOpen()",
            "!Mode->IsFocusLossGuardActive()", "!Mode->IsManualRacePauseActive()",
            "!Race.IsFinished()", "Car->IsRacePhysicsReady()",
            "Car->GetGroundContactReadout()",
        ):
            self.assertIn(token, contract)
        self.assertIn("Race.GetElapsedSeconds(), LiveGround, bSimulationGroundEligible", self.draw)
        self.assertNotIn("AdvanceRaceClock(", self.hud)
        self.assertNotIn("RegisterCheckpoint(", self.hud)
        self.assertNotIn("Chassis->AddForce(", self.hud)

    def test_session_replacement_teleport_and_wrong_pawn_reset(self):
        self.assertIn("latebrake::SimulationGroundCoverage SimulationGround;", self.header)
        start = self.draw.index("GroundCoveragePawn.Get() != Car")
        stop = self.draw.index("SimulationGround.Observe(", start)
        condition = self.draw[start:stop]
        self.assertIn("GroundCoverageSession != CurrentGroundSession", condition)
        self.assertIn("GroundCoverageTeleport != CurrentGroundTeleport", condition)
        self.assertIn("SimulationGround.Reset();", condition)
        early = self.draw.split("const latebrake::HudLayout", 1)[0]
        self.assertIn("if (!Mode || !Car)", early)
        self.assertIn("GroundCoveragePawn.Reset();", early)

    def test_optional_height_bounded_replacement_preserves_instant_fallback(self):
        pos = self.draw.index("const auto GroundWindow = SimulationGround.Read()")
        section = self.draw[self.draw.rindex("if (!bCompact", 0, pos):
                            self.draw.index("// Prototype chassis-based tire condition", pos)]
        self.assertIn("VerticalPlan.MaxTelemetryLines >= 28", section)
        self.assertIn("if (bSimulationGroundEligible && GroundWindow.HasCoverage)", section)
        self.assertIn("else if (Contact.Live)", section)
        self.assertIn("GROUND %s  %d/4 | TRACTION %d%%", section)
        self.assertIn("SIM 4S F/P/O", section)
        self.assertEqual(section.count("Line(FString::Printf("), 2)
        self.assertNotIn("DrawText(", section)


if __name__ == "__main__":
    unittest.main()
