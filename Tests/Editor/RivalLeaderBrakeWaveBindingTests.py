"""Bind normal following to measured extra deceleration without actuator authority."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class RivalLeaderBrakeWaveBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        def read(path):
            return (ROOT / path).read_text(encoding="utf-8")
        cls.actor = read("Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp")
        cls.evidence = read("Source/Latebrake/Private/AI/RivalLeaderDecelerationEvidence.cpp")
        cls.provider = read("Source/Latebrake/Private/AI/RivalLeaderBrakeWave.cpp")
        cls.cmake = read("Tests/Standalone/CMakeLists.txt")

    def test_existing_headway_pit_emergency_pass_and_checkpoint_owners_win(self):
        actor = self.actor.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        order = ("RivalGateTrace.Sample(", "Route.ObserveVerifiedGate(",
                 "Mode->ObserveRivalVerifiedGate();", "Route.ReportRecoveryResult(",
                 "PassIntent.Apply(", "PassReturn.Apply(", "LocalHeadway.Apply(",
                 "PitMergeCourtesy.Apply(", "YieldRivalToPlayer(", "FollowingBrakeHold.Apply(",
                 "ResolveRivalPassTraffic(", "OncomingYield.Apply(",
                 "LeaderBrakeWave.Apply(Oncoming.Command", "FollowingCommand = BrakingWave.Command",
                 "ModerateRivalYawRate(", "BrakingWave.PositiveThrottleCeiling));",
                 "SetAutonomousControls(static_cast<float>(SafeSpinCommand.Throttle)")
        positions = [actor.index(x) for x in order]
        self.assertEqual(positions, sorted(positions))
        self.assertEqual(actor.count("Mode->ObserveRivalVerifiedGate();"), 1)
        self.assertIn("ObservedPlayerPlacement, bJunctionPairQualified", actor)
        self.assertIn("ObstructionHistory.Observe(", actor)
        self.assertIn("GridLaunch.PositiveThrottleCeiling < 1.0 || BrakingWave.PositiveThrottleCeiling", actor)

    def test_real_signed_velocity_pose_same_epoch_and_extra_loss_only(self):
        for marker in ("SameMotionEpoch(input)", "Previous.LeaderPlacement == s.LeaderPlacement",
                       "oldSpeed - measured.LeaderForwardCmS", "MotionMatches(",
                       "FleetLanePoseFitsSlab", "ClipFleetPassAxis(", "AddDrop(",
                       "MinimumEvidenceFrames", "MinimumEvidenceSeconds"):
            self.assertIn(marker, self.evidence)
        for marker in ("brakingTravel", "steadyGap - ordinaryReserve",
                       "steadyGap - reducedGap", "needed - reducedGap",
                       "command.Brake || command.Arrived", "std::min(command.Throttle, Ceiling)",
                       "ReleaseImmediately()", "Phase::Legacy"):
            self.assertIn(marker, self.provider)
        for forbidden in ("ObserveVerifiedGate", "TryRecoverTo", "SetActorLocation",
                          "SetAutonomousControls", ".Brake =", ".Steering =", "BrakePressed"):
            self.assertNotIn(forbidden, self.provider + self.evidence)
        for name in ("RivalLeaderBrakeWave.cpp", "RivalLeaderDecelerationEvidence.cpp"):
            self.assertIn(name, self.cmake)
