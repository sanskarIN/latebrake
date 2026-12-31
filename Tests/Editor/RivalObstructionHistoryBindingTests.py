"""Prove binding and authority order, not a native game run."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class RivalObstructionHistoryBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        def read(path):
            return (ROOT / path).read_text(encoding="utf-8")
        cls.actor = read("Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp")
        cls.provider = read("Source/Latebrake/Private/AI/RivalObstructionHistory.cpp")
        cls.cmake = read("Tests/Standalone/CMakeLists.txt")

    def test_only_qualified_previous_interval_can_exclude_optional_recovery(self):
        tick = self.actor.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        checks = (
            "RivalGateTrace.Sample(", "OpponentEpoch.Observe({",
            "bPreviousObstruction = bSimulationTraffic && bPlayerReady",
            "TrafficEpoch.AllowOptionalTraffic && ObstructionHistory.ExcludesStallOrNewPass(",
            "Next, ObservedPlayerActor, ObservedPlayerPlacement, HeadwayObservationSequence",
            "bStallEvidenceBlockedByTraffic =", "bVerifiedGateCrossed, bStallEvidenceBlockedByTraffic,",
            "Mode->ObserveRivalVerifiedGate();", "Route.ReportRecoveryResult(",
        )
        indexes = [tick.index(x) for x in checks]
        self.assertEqual(indexes, sorted(indexes))
        self.assertEqual(tick.count("Mode->ObserveRivalVerifiedGate();"), 1)
        self.assertIn("(!bCommittedPass && !Observation.Advanced &&", tick)
        self.assertIn("(bPreviousObstruction || RecoveryCorridorHandoff.OwnsPlacement())", tick)

    def test_real_emergency_and_tactics_outrank_history(self):
        tick = self.actor.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        checks = (
            "PassReturn.Apply(", "LocalHeadway.Apply(", "PitMergeCourtesy.Apply(",
            "YieldRivalToPlayer(", "FollowingBrakeHold.Apply(", "ResolveRivalPassTraffic(",
            "ObstructionHistory.Observe({", "ReentrySupport.Live && ReentrySupport.QualifiedProbes >= 2",
            "!RearCourtesy.OwnsLane() && !PassResolution.AbortPassing",
            "TrafficCommand.Brake && !HeadwayCommand.Brake", "RoadEdgeReentry.Apply(",
            "RearCourtesy.Apply(", "ObstructionHistory.ApplyHandback(Courtesy.Command);",
            "ModerateRivalYawRate(", "SpinThrottleGuard.Apply(",
        )
        indexes = [tick.index(x) for x in checks]
        self.assertEqual(indexes, sorted(indexes))

    def test_provider_is_throttle_only_and_binds_physical_admission(self):
        for marker in ("FleetLanePoseFitsSlab", "ClipFleetPassAxis", "MotionCoherent(",
                       "s.Sequence <= LastFrame", "EpisodeSeparatingSeconds",
                       "std::min(command.Throttle", "!command.Brake && !command.Arrived"):
            self.assertIn(marker, self.provider)
        for forbidden in ("TryRecoverTo", "SetAutonomousControls", "ObserveVerifiedGate",
                          "Steering =", ".Brake =", "RaceProgress", "SetActorLocation"):
            self.assertNotIn(forbidden, self.provider)
        self.assertIn("RivalObstructionHistory.cpp", self.cmake)
