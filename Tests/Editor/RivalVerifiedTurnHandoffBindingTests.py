"""Verified turn handoff uses actual directed gate events and never replaces brake ownership."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class RivalVerifiedTurnHandoffBindingTests(unittest.TestCase):
    def test_only_verified_gate_then_observed_ground_player_and_downstream_safety(self):
        actor = (ROOT / "Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp").read_text(encoding="utf-8")
        tick = actor.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        order = ("RivalGateTrace.Sample(", "Route.ObserveVerifiedGate(",
                 "if (Observation.Advanced)", "Mode->ObserveRivalVerifiedGate()",
                 "VerifiedTurnHandoff.OnVerifiedGate(Next, Route.GetNextWaypoint())",
                 "TurnContact = GetGroundContactReadout()", "VerifiedTurnHandoff.Observe({",
                 "RouteCommand.Steering = ExitSteering.Steering", "ApplyRivalDifficulty(",
                 "Command.Throttle = std::min(Command.Throttle, TurnHandoff.ThrottleCeiling)",
                 "GripPace.Apply(", "YieldRivalToPlayer(HeadwayCommand, {",
                 "ResolveRivalPassTraffic(")
        offsets = [tick.index(key) for key in order]
        self.assertEqual(offsets, sorted(offsets))
        self.assertIn("TurnContact.Live && GetSurfaceTraction().HasValidSample()", tick)
        self.assertIn("bAllowOpponentTactics && bPlayerReady", tick)
        self.assertIn("TurnHandoff.UsesAim() && !RouteCommand.Brake && !RouteCommand.Arrived", tick)
        self.assertEqual(tick.count("VerifiedTurnHandoff.OnVerifiedGate("), 1)
        self.assertGreaterEqual(tick.count("VerifiedTurnHandoff.Reset();"), 5)

    def test_provider_and_fixture_share_the_actual_authored_geometry_path(self):
        body = (ROOT / "Source/Latebrake/Private/AI/RivalVerifiedTurnHandoff.cpp").read_text(encoding="utf-8")
        cmake = (ROOT / "Tests/Standalone/CMakeLists.txt").read_text(encoding="utf-8")
        for token in ("PaddedOverlap(RoadBounds(incoming), RoadBounds(outgoing), inset)",
                      "region.Contains(center)", "region.Contains(target)",
                      "PaddedSweepMayIntersect(", "CrossesAuthoredBarrier(center, target, radius)",
                      "ExitEvidence >= ExitConfirmSeconds",
                      "MinimumExitProgressCm", "Elapsed >= MaximumSeconds"):
            self.assertIn(token, body)
        for forbidden in ("SetActorLocation(", "TryRecoverTo(", "GetRace(",
                          "ObserveVerifiedGate(", "AddForce(", "SetAutonomousControls("):
            self.assertNotIn(forbidden, body)
        self.assertIn("add_latebrake_portable_research_test(RivalVerifiedTurnHandoff)", cmake)
        self.assertIn("../../Source/Latebrake/Private/AI/RivalVerifiedTurnHandoff.cpp", cmake)


if __name__ == "__main__":
    unittest.main()
