"""Verify exact optional post-recovery control ordering, no Unreal execution."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class RivalRecoveryCorridorHandoffBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        def read(path):
            return (ROOT / path).read_text(encoding="utf-8")
        cls.actor = read("Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp")
        cls.provider = read("Source/Latebrake/Private/AI/RivalRecoveryCorridorHandoff.cpp")
        cls.cmake = read("Tests/Standalone/CMakeLists.txt")

    def test_approved_lateral_corridor_only_after_existing_teleport_and_report(self):
        tick = self.actor.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        order = ("RivalGateTrace.Sample(", "Route.ObserveVerifiedGate(",
                 "Mode->ObserveRivalVerifiedGate();", "if (Observation.NeedsRecovery)",
                 "TryRecoverTo(", "Route.ReportRecoveryResult(bRecovered)",
                 "RejoinPace.OnRecoveryResult(", "RecoveryCorridorHandoff.OnVerifiedLateralPlacement(",
                 "bSimulationRecovery && bReported && bRecovered",
                 "GetTeleportRevision(), ObservedPlayerActor, ObservedPlayerPlacement",
                 "SetAutonomousControls(0.f, 0.f, !bRecovered);")
        offsets = [tick.index(x) for x in order]
        self.assertEqual(offsets, sorted(offsets))
        self.assertEqual(tick.count("Mode->ObserveRivalVerifiedGate();"), 1)
        for expected in ("SingleRivalRecoveryStatus::LateralClear",
                         "TrySingleRivalRecoveryPose(gate", "NearPoint(s.Rival.Position, Landing.Position",
                         "input.OwnPlacement != OwnPlacement", "input.PlayerPlacement != PlayerPlacement"):
            self.assertIn(expected, self.provider)

    def test_previous_traffic_and_later_yaw_and_throttle_filters_keep_authority(self):
        tick = self.actor.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        order = ("YieldRivalToPlayer(", "FollowingBrakeHold.Apply(", "ResolveRivalPassTraffic(",
                 "RoadEdgeReentry.Apply(", "RearCourtesy.Apply(", "JunctionConflictPace.Apply(",
                 "RecoveryCorridorHandoff.Apply(", "ReentrySupport.QualifiedProbes >= 2 &&",
                 "OncomingYield.Apply(RecoveryCorridor.Command", "ModerateRivalYawRate(",
                 "SpinThrottleGuard.Apply(", "RejoinPace.Apply(",
                 "static_cast<float>(RecoveryCorridor.PositiveThrottleCeiling)",
                 "SetAutonomousControls(static_cast<float>(SafeSpinCommand.Throttle)")
        points = [tick.index(x, tick.index("RecoveryCorridorHandoff.Apply(")
                           if x == "ReentrySupport.QualifiedProbes >= 2 &&" else 0)
                  for x in order]
        self.assertEqual(points, sorted(points))
        self.assertIn("if (incoming.Brake)", self.provider)
        self.assertIn("return Output(incoming, Phase::BrakeAuthority);", self.provider)
        self.assertIn("return Output(incoming, Phase::Legacy);", self.provider)

    def test_both_sweeps_real_pavement_and_no_external_state_changes(self):
        self.assertEqual(self.provider.count("SweepPlanarFootprints("), 2)
        for mark in ("FleetLanePoseFitsSlab({target, road.Heading}", "ClearDwellSeconds",
                     "TargetLane = currentLane", "MaximumTravelCm", "MaximumSteering"):
            self.assertIn(mark, self.provider)
        for forbidden in ("ObserveVerifiedGate", "TryRecoverTo", "SetActorLocation",
                          "SetAutonomousControls", ".Brake ="):
            self.assertNotIn(forbidden, self.provider)
        self.assertIn("RivalRecoveryCorridorHandoff.cpp", self.cmake)
