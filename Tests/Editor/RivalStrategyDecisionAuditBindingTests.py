"""Prove the optional diagnostic reports real requests without owning them."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class RivalStrategyDecisionAuditBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        def read(path):
            return (ROOT / path).read_text(encoding="utf-8")
        cls.actor = read("Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp")
        cls.provider = read("Source/Latebrake/Private/AI/RivalStrategyDecisionAudit.cpp")
        cls.mode = read("Source/Latebrake/Private/Game/LatebrakeRaceGameMode.cpp")
        cls.cmake = read("Tests/Standalone/CMakeLists.txt")

    def test_independent_motion_sample_and_real_verified_boundary(self):
        tick = self.actor.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        order = ("StrategyDecisionAudit.ObserveLaterMotion(", "RivalGateTrace.Sample(",
                 "Route.ObserveVerifiedGate(", "Mode->ObserveRivalVerifiedGate();",
                 "StrategyDecisionAudit.CloseVerifiedGate(", "ObservedSectorPace.OnVerifiedBoundary(",
                 "StrategyDecisionAudit.RecordRequest(", "SetAutonomousControls(static_cast<float>",
                 "Super::Tick(DeltaSeconds);")
        offsets = [tick.index(x) for x in order[:-1]]
        offsets.append(tick.index(order[-1], offsets[-1]))
        self.assertEqual(offsets, sorted(offsets))
        self.assertIn("StrategyGround.QualifiedProbes, StrategyGround.Live && IsRacePhysicsReady()", tick)
        self.assertIn("frame.WorldFrame - LastRequest != 1", self.provider)
        self.assertIn("frame.Key != Scope", self.provider)

    def test_debug_requests_bound_to_actual_outputs_not_estimated_forces(self):
        record = self.actor.split("StrategyDecisionAudit.RecordRequest({", 1)[1].split("});", 1)[0]
        keys = ("RouteCommand", "Command", "ProposedPass.Command", "PitBerth.Output.Command",
                "SafePassCommand", "FollowingPacedCommand",
                "HeadwayCommand", "TrafficCommand", "HeldTrafficCommand", "PassResolution.Command",
                "RoadEdge.Command", "Courtesy.Command", "ObstructionPaced", "JunctionPaced",
                "RecoveryCorridor.Command", "Oncoming.Command", "BrakingWave.Command", "SafeTrafficCommand",
                "SpinLimitedCommand", "PostRejoinCommand", "Landing.Command", "GridLaunch.Command",
                "SectorPace.Command")
        requests = record.split("{RouteCommand, ", 1)[1].split("},", 1)[0]
        self.assertEqual([x.strip() for x in requests.split(",")], list(keys[1:]))
        self.assertIn("requested_filter_cap_frames", self.actor)
        self.assertIn("mean_observed_speed_cm_s", self.actor)
        self.assertNotIn("LATEBRAKE_RIVAL_STRATEGY", self.mode)
        self.assertIn("LATEBRAKE_RACE_AUDIT v=1", self.mode)
        self.assertNotIn("SetAutonomousControls", self.provider)
        self.assertNotIn("ObserveRivalVerifiedGate", self.provider)
        self.assertIn("RivalStrategyDecisionAudit.cpp", self.cmake)
