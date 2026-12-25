"""Validate verified boundary, measured actor input and throttle-only handoff."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class RivalObservedSectorPaceBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        def read(path):
            return (ROOT / path).read_text(encoding="utf-8")
        cls.actor = read("Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp")
        cls.history = read("Source/Latebrake/Private/AI/RivalSectorPaceHistory.cpp")
        cls.provider = read("Source/Latebrake/Private/AI/RivalObservedSectorPace.cpp")
        cls.cmake = read("Tests/Standalone/CMakeLists.txt")

    def test_verified_gate_and_read_only_clock_remain_adjudicated_before_any_learning(self):
        actor = self.actor.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        order = ("RivalGateTrace.Sample(", "Route.ObserveVerifiedGate(",
                 "if (Observation.Advanced)", "Mode->ObserveRivalVerifiedGate();",
                 "ObservedSectorPace.OnVerifiedBoundary(",
                 "Mode->GetRace().GetElapsedSeconds(), {CurrentSessionRevision, GetTeleportRevision()}",
                 "VerifiedTurnHandoff.OnVerifiedGate(", "Route.ReportRecoveryResult(",
                 "YieldRivalToPlayer(", "FollowingBrakeHold.Apply(", "ResolveRivalPassTraffic(",
                 "OncomingYield.Apply(", "LandingHandback.Apply(", "GridLaunchExposure.Apply(",
                 "ObservedSectorPace.Apply(GridLaunch.Command", "SectorPace.PositiveThrottleCeiling",
                 "SafeSpinCommand = SectorPace.Command", "SetAutonomousControls(static_cast<float>")
        offsets = [actor.index(x) for x in order]
        self.assertEqual(offsets, sorted(offsets))
        self.assertEqual(actor.count("Mode->ObserveRivalVerifiedGate();"), 1)

    def test_clean_profile_cannot_use_unverified_time_traffic_reversal_or_its_own_cap(self):
        for marker in ("boundary.VerifiedSuccessor !=", "Pending.LastFrame >= boundary.Frame",
                       "observedClockDelta > 0.0", "Pending.Tainted || Pending.Assisted",
                       "motion.Phase > sought", "RivalSectorLandmarks[Pending.Landmarks]",
                       "Pending.HighPhase - motion.Phase", "MaximumDurationRatio",
                       "MaximumPaceRatio", "MotionMatches("):
            self.assertIn(marker, self.history)
        self.assertIn("TrafficCommand.Brake && !HeadwayCommand.Brake", self.actor)
        self.assertIn("bObservedSectorBusy", self.actor)
        self.assertIn("Evidence.ExcludeAssistedVisit()", self.provider)

    def test_caps_use_authored_distance_and_leave_earlier_safety_and_arcade_exact(self):
        self.assertIn("RivalSectorLandmarks[i] - motion.Phase", self.provider)
        self.assertIn("candidates >= 2", self.provider)
        self.assertIn("!ValidCommand(incoming) || incoming.Brake || incoming.Arrived",
                      self.provider)
        self.assertIn("return Preserved(incoming, Phase::Legacy);", self.provider)
        for forbidden in ("ObserveVerifiedGate", "TryRecoverTo", "SetActorLocation",
                          "SetAutonomousControls", ".Brake =", ".Steering ="):
            self.assertNotIn(forbidden, self.history + self.provider)
        for name in ("RivalSectorPaceHistory.cpp", "RivalObservedSectorPace.cpp"):
            self.assertIn(name, self.cmake)
