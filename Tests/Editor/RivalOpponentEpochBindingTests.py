"""Prove measured opponent changes cannot authorize optional stale rival decisions."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class RivalOpponentEpochBindingTests(unittest.TestCase):
    def test_opponent_revision_rebases_tactics_not_the_physical_rival_crossing(self):
        actor = (ROOT / "Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp").read_text(encoding="utf-8")
        tick = actor.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        order = ("RivalGateTrace.Sample(", "Player->GetTeleportRevision()",
                 "OpponentEpoch.Observe({", "ResetOpponentTrafficMemory();",
                 "Route.ObserveVerifiedGate(", "bAllowOpponentTactics =",
                 "StraightPassAssist.Apply(", "YieldRivalToPlayer(HeadwayCommand, {",
                 "ResolveRivalPassTraffic(")
        indices = [tick.index(key) for key in order]
        self.assertEqual(indices, sorted(indices))
        snapshot = tick[indices[0]:indices[2]]
        self.assertIn("Player->GetUniqueID()", snapshot)
        sample = tick[indices[2]:indices[3]]
        self.assertIn("ObservedPlayerActor, ObservedPlayerPlacement", sample)
        self.assertIn("++OpponentEpochSequence", sample)
        self.assertIn("bSimulationTraffic, bPlayerReady", sample)
        self.assertIn("!TrafficEpoch.AllowOptionalTraffic", tick)
        self.assertIn("!Reapproach.Reapproaching && TrafficEpoch.AllowOptionalTraffic", tick)
        self.assertIn("!bAllowOpponentTactics", tick)
        memory = actor.split("void ALatebrakeRivalCar::ResetOpponentTrafficMemory()", 1)[1].split("void ", 1)[0]
        for token in ("StraightPassAssist.Reset()", "PassReturn.Reset()", "PitMergeCourtesy.Reset()",
                      "FollowingBrakeHold.Reset()", "PassIntent.Reset()", "LocalHeadway.Reset()"):
            self.assertIn(token, memory)
        for forbidden in ("RivalGateTrace.Reset", "Route.Reset", "ReportRecoveryResult",
                          "SetAutonomousControls", "RejoinPace.Reset"):
            self.assertNotIn(forbidden, memory)

    def test_reacquisition_links_provider_and_retains_actor_and_revision_checks(self):
        policy = (ROOT / "Source/Latebrake/Private/AI/RivalOpponentEpoch.cpp").read_text(encoding="utf-8")
        cmake = (ROOT / "Tests/Standalone/CMakeLists.txt").read_text(encoding="utf-8")
        for token in ("s.Frame <= LastFrame", "s.Actor != Actor",
                      "s.PlacementRevision != PlacementRevision",
                      "ObservedFrames >= MinimumFrames",
                      "ObservedSeconds >= AcquireSeconds"):
            self.assertIn(token, policy)
        self.assertIn("OpponentEpochStatus::Legacy, true, false", policy)
        self.assertIn("add_latebrake_portable_research_test(RivalOpponentEpoch)", cmake)
        self.assertIn("../../Source/Latebrake/Private/AI/RivalOpponentEpoch.cpp", cmake)


if __name__ == "__main__":
    unittest.main()
