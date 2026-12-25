"""Source checks for the Unreal command path, not a native simulation."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class RivalRearCourtesyBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        def read(path):
            return (ROOT / path).read_text(encoding="utf-8")
        cls.actor = read("Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp")
        cls.provider = read("Source/Latebrake/Private/AI/RivalRearCourtesy.cpp")
        cls.cmake = read("Tests/Standalone/CMakeLists.txt")

    def test_real_observation_and_authorities_precede_courtesy_and_yaw(self):
        tick = self.actor.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        order = (
            "RivalGateTrace.Sample(", "HandlingBridge.Observe({",
            "OpponentEpoch.Observe({", "RearCourtesy.OwnsLane()",
            "Route.ObserveVerifiedGate(", "Mode->ObserveRivalVerifiedGate()",
            "Route.ReportRecoveryResult(", "StraightPassAssist.Apply(",
            "PassReturn.Apply(", "LocalHeadway.Apply(", "PitMergeCourtesy.Apply(",
            "YieldRivalToPlayer(", "ResolveRivalPassTraffic(", "RoadEdgeReentry.Apply(",
            "RearCourtesy.Apply(RoadEdge.Command", "ModerateRivalYawRate(FollowingCommand",
            "SpinThrottleGuard.Apply(",
        )
        offsets = [tick.index(x) for x in order]
        self.assertEqual(offsets, sorted(offsets))
        self.assertIn("ProposedPass = !bAllowOpponentTactics || RearCourtesy.OwnsLane()", tick)
        for anchor in ("PassSample, ObservedPlayerActor, ObservedPlayerPlacement",
                       "ReentrySupport.QualifiedProbes >= 2",
                       "bPlayerReady && Player->IsLocallyControlled()",
                       "TurnHandoff.OwnsTransition() || Passing.Passing || bCommittedPass"):
            self.assertIn(anchor, tick)
        self.assertEqual(tick.count("Mode->ObserveRivalVerifiedGate()"), 1)

    def test_provider_is_non_authoritative_and_steady_arcade_passthrough(self):
        for token in ("ObserveVerifiedGate", "ObserveRivalVerifiedGate", "TryRecoverTo",
                      "SetActorLocation", "SetAutonomousControls", "RaceProgress"):
            self.assertNotIn(token, self.provider)
        begin = self.provider.index("if (!s.Simulation)")
        self.assertIn("return {upstream, Phase, 0.0};", self.provider[begin:begin + 150])
        self.assertIn("FleetLanePoseFitsSlab", self.provider)
        self.assertIn("MaximumMovingSeconds", self.provider)
        self.assertIn("QualifiedReturn(m) && SafeTarget(road, m, 0.0)", self.provider)

    def test_target_links_real_implementation(self):
        self.assertIn("add_latebrake_portable_research_test(RivalRearCourtesy)", self.cmake)
        self.assertIn("../../Source/Latebrake/Private/AI/RivalRearCourtesy.cpp", self.cmake)
