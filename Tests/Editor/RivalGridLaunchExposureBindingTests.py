"""Route actual gameplay observations, not a mocked Unreal clock."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class RivalGridLaunchExposureBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        def read(path):
            return (ROOT / path).read_text(encoding="utf-8")
        cls.actor = read("Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp")
        cls.provider = read("Source/Latebrake/Private/AI/RivalGridLaunchExposure.cpp")
        cls.mode = read("Source/Latebrake/Private/Game/LatebrakeRaceGameMode.cpp")
        cls.cmake = read("Tests/Standalone/CMakeLists.txt")

    def test_post_green_timing_and_scoring_remain_authoritative(self):
        tick = self.actor.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        order = ("Mode->IsRaceStartGreen()", "RivalGateTrace.Sample(",
                 "Route.ObserveVerifiedGate(", "Mode->ObserveRivalVerifiedGate();",
                 "Route.ReportRecoveryResult(", "YieldRivalToPlayer(",
                 "LandingHandback.Apply(", "GridLaunchExposure.Apply(",
                 "CurrentSessionRevision, GetTeleportRevision(), ObservedPlayerPlacement",
                 "Mode->GetRace().GetElapsedSeconds(), Mode->GetRaceStartPhase()",
                 "Route.GetNextWaypoint() == 0 && Route.GetCompletedLaps() == 0",
                 "GridLaunch.PositiveThrottleCeiling", "SetAutonomousControls(static_cast<float>",
                 "Super::Tick(DeltaSeconds);")
        offsets = [tick.index(a) for a in order[:-1]]
        offsets.append(tick.index(order[-1], offsets[-1]))
        self.assertEqual(offsets, sorted(offsets))
        self.assertEqual(tick.count("Mode->ObserveRivalVerifiedGate();"), 1)
        self.assertIn("StartLights.Advance(", self.mode)
        self.assertIn("AdvancePlayerRaceClockIfReady(", self.mode)

    def test_actual_two_grid_paths_and_forward_overlap_no_late_arming(self):
        for anchor in ("s.Rival, RivalStart", "s.Leader, PlayerStart",
                       "input.StartPhase == RaceStartPhase::Go", "LatestGridAnchorSeconds",
                       "s.NextGate == 0", "elapsed > 0.0", "SweepPlanarFootprints(",
                       "front < MinimumFrontAtOverlapCm", "Dot(s.LeaderVelocity, road.Right)",
                       "Threat", "LaunchWindowSeconds", "ConfirmClearSeconds"):
            self.assertIn(anchor, self.provider)
        self.assertIn("bJunctionPairQualified,", self.actor)
        self.assertIn("Contact::RearOrSide", self.provider)

    def test_arcade_emergency_and_no_write_authority(self):
        for forbidden in ("ObserveVerifiedGate", "SetActorLocation", "TryRecoverTo",
                          ".Steering =", ".Brake =", "SetAutonomousControls", "Advance("):
            self.assertNotIn(forbidden, self.provider)
        self.assertIn("!command.Brake && !command.Arrived", self.provider)
        self.assertIn("return Output(command, Phase::Legacy);", self.provider)
        self.assertIn("RivalGridLaunchExposure.cpp", self.cmake)
