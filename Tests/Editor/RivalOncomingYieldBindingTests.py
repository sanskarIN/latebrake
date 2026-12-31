"""Validate command authority and live source role, not Unreal execution."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class RivalOncomingYieldBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        def read(path):
            return (ROOT / path).read_text(encoding="utf-8")
        cls.actor = read("Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp")
        cls.geometry = read("Source/Latebrake/Private/AI/RivalOncomingCorridor.cpp")
        cls.provider = read("Source/Latebrake/Private/AI/RivalOncomingYield.cpp")
        cls.cmake = read("Tests/Standalone/CMakeLists.txt")

    def test_real_traffic_scoring_and_all_previous_priority_stay_before_oncoming(self):
        actor = self.actor.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        order = ("RivalGateTrace.Sample(", "Route.ObserveVerifiedGate(",
                 "Mode->ObserveRivalVerifiedGate();", "Route.ReportRecoveryResult(",
                 "OncomingYield.OwnsLane()", "YieldRivalToPlayer(", "FollowingBrakeHold.Apply(",
                 "ResolveRivalPassTraffic(", "ObstructionHistory.Observe(",
                 "RearCourtesy.Apply(", "JunctionConflictPace.Apply(",
                 "RecoveryCorridorHandoff.Apply(", "OncomingYield.Apply(RecoveryCorridor.Command",
                 "LeaderBrakeWave.Apply(Oncoming.Command", "ModerateRivalYawRate(",
                 "SpinThrottleGuard.Apply(", "Oncoming.PositiveThrottleCeiling",
                 "SetAutonomousControls(static_cast<float>(SafeSpinCommand.Throttle)")
        indexes = [actor.index(x) for x in order]
        self.assertEqual(indexes, sorted(indexes))
        self.assertIn("ObservedPlayerPlacement, bJunctionPairQualified", actor)
        self.assertIn("RecoveryCorridorHandoff.OwnsPlacement() || Observation.Advanced", actor)
        self.assertEqual(actor.count("Mode->ObserveRivalVerifiedGate();"), 1)

    def test_both_piecewise_paths_checked_against_road_barriers_and_actual_motion(self):
        for marker in ("FleetLanePoseFitsSlab", "MinimumRoadLengthCm", "TouchesBarrier(chord",
                       "SweptPlayer(chord", "SweepPlanarFootprints", "MaxInitialBodyForecastSeconds",
                       "playerForward <= -MinimumOncomingSpeed", "const Chunk shift",
                       "const Chunk hold", "DeclaredLateralMargin"):
            self.assertIn(marker, self.geometry)
        for marker in ("MotionContinuous", "HasPassedOrDeparted", "observedProgress",
                       "MaximumActivitySeconds", "PlayerPlacement", "incoming.Brake"):
            self.assertIn(marker, self.provider)
        self.assertIn("return Output(incoming, Phase::Legacy);", self.provider)
        for forbidden in ("ObserveVerifiedGate", "SetActorLocation", "TryRecoverTo", ".Brake ="):
            self.assertNotIn(forbidden, self.provider)
        for name in ("RivalOncomingCorridor.cpp", "RivalOncomingYield.cpp"):
            self.assertIn(name, self.cmake)
