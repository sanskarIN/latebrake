"""Source-level authority and direct provider registration for pass arbitration."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class RivalPassIntentArbiterBindingTests(unittest.TestCase):
    def test_measured_snapshot_then_proposal_then_existing_emergency_policy(self):
        s = (ROOT / "Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp").read_text(encoding="utf-8")
        tick = s.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        order = ("Route.ObserveVerifiedGate(", "latebrake::RivalLocalHeadwaySample LocalTrafficSnapshot{",
                 "const bool bCommittedPass = StraightPassAssist.IsActive();",
                 "const latebrake::RivalPassOutput ProposedPass",
                 "PassIntent.Apply(Command, ProposedPass, LocalTrafficSnapshot, bCommittedPass)",
                 "PassReturn.Apply(", "LocalHeadway.Apply(", "YieldRivalToPlayer(HeadwayCommand, {",
                 "ResolveRivalPassTraffic(")
        positions = [tick.index(key) for key in order]
        self.assertEqual(positions, sorted(positions))
        snapshot = tick[positions[1]:positions[2]]
        self.assertIn("LeaderActor, ++HeadwayObservationSequence", snapshot)
        self.assertIn("ELatebrakeHandlingMode::SimulationInspired", snapshot)
        self.assertIn("{Velocity.X, Velocity.Y}, {PlayerVelocity.X, PlayerVelocity.Y}", snapshot)
        self.assertIn("bPlayerReady && bCornerPhysicsQualified && BrakeForecast.Valid", snapshot)
        self.assertGreaterEqual(tick.count("PassIntent.Reset();"), 4)
        abort = tick.split("PassIntentDisposition::Veto", 1)[1].split("LegacyPassing =", 1)[0]
        self.assertIn("StraightPassAssist.AbortUntilGateChange();", abort)
        self.assertIn("PassReturn.Cancel();", abort)

    def test_no_new_authority_and_provider_is_compiled_by_its_test(self):
        policy = (ROOT / "Source/Latebrake/Private/AI/RivalPassIntentArbiter.cpp").read_text(encoding="utf-8")
        cmake = (ROOT / "Tests/Standalone/CMakeLists.txt").read_text(encoding="utf-8")
        for required in ("actual.Sequence <= Sequence", "ConsistentMotion(", "ClipFleetPassAxis(",
                         "SweptCurveEntersLane(offset, leader.Lateral, 0.0",
                         "route.Throttle = std::min(route.Throttle, proposal.Command.Throttle)"):
            self.assertIn(required, policy)
        for forbidden in ("SetAutonomousControls(", "TryRecoverTo(", "ObserveVerifiedGate(",
                          "SpawnActor(", "GetControlRotation("):
            self.assertNotIn(forbidden, policy)
        self.assertIn("add_latebrake_portable_research_test(RivalPassIntentArbiter)", cmake)
        self.assertIn("../../Source/Latebrake/Private/AI/RivalPassIntentArbiter.cpp", cmake)


if __name__ == "__main__":
    unittest.main()
