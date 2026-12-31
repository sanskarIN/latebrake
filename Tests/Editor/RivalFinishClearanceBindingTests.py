"""Verify the real actor keeps the final timing/checkpoint path independent of neutral clearance."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class RivalFinishClearanceBindingTests(unittest.TestCase):
    def test_actor_uses_zero_throttle_and_steer_only_and_stops_with_human_race(self):
        actor = (ROOT / "Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp").read_text(encoding="utf-8")
        controller, tick = actor.split("void ALatebrakeRivalCar::Tick(", 1)
        finish = controller.split("void ALatebrakeRivalCar::ApplyFinishClearance(", 1)[1]
        self.assertIn("if (!FinishClearance.Active() || !bRaceStillOpen)", finish)
        self.assertIn("ApplyRivalCornerBrakeEnvelope(", finish)
        self.assertIn("Brake.SafeDecelerationCmPerSecondSquared", finish)
        self.assertIn("GetTeleportRevision()", finish)
        self.assertIn("Player->GetTeleportRevision()", finish)
        self.assertIn("SetAutonomousControls(0.f, 0.f, Rollout.Brake)", finish)
        self.assertNotIn("RivalGateTrace.Sample(", finish)
        self.assertNotIn("Route.ObserveVerifiedGate(", finish)
        order = (
            "Mode->HasLocalPlayerDriver(), Route.IsFinished() && !FinishClearance.Active()",
            "if (Route.IsFinished())", "ApplyFinishClearance(DeltaSeconds, !Mode->GetRace().IsFinished())",
            "RivalGateTrace.Sample(", "Route.ObserveVerifiedGate(",
            "if (Observation.Completed)", "FinishClearance.BeginAtVerifiedFinish(Next)",
        )
        locations = [tick.index(item) for item in order]
        self.assertEqual(locations, sorted(locations))
        finish_transition = tick.split("if (Observation.Completed)", 1)[1]
        self.assertIn("GetHandlingMode() == ELatebrakeHandlingMode::SimulationInspired", finish_transition)
        self.assertIn("SetAutonomousControls(0.f, 0.f, true);", finish_transition)
        self.assertEqual(tick.count("FinishClearance.BeginAtVerifiedFinish("), 1)

    def test_production_link_checks_actual_runoff_and_does_not_create_race_authority(self):
        policy = (ROOT / "Source/Latebrake/Private/AI/RivalFinishClearance.cpp").read_text(encoding="utf-8")
        cmake = (ROOT / "Tests/Standalone/CMakeLists.txt").read_text(encoding="utf-8")
        for marker in ("!s.RaceStillOpen || !s.RivalOwnRouteComplete", "MaximumCoastSeconds",
                       "MaximumPlayerClosingHorizonSeconds", "WithinAsphalt(end, slab, padded)",
                       "AuthoredRunoffClear(s.Rival.Position, end, padded)"):
            self.assertIn(marker, policy)
        for marker in ("ObserveVerifiedGate(", "ReportRecoveryResult(", "SetActorLocation(",
                       "SetAutonomousControls(", "AddForce(", "RegisterCheckpoint("):
            self.assertNotIn(marker, policy)
        self.assertIn("add_latebrake_portable_research_test(RivalFinishClearance)", cmake)
        self.assertIn("../../Source/Latebrake/Private/AI/RivalFinishClearance.cpp", cmake)


if __name__ == "__main__":
    unittest.main()
