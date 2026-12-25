"""Verify live routing and kernel use; no Unreal runtime is run."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class RivalJunctionConflictPaceBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        def read(path):
            return (ROOT / path).read_text(encoding="utf-8")
        cls.actor = read("Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp")
        cls.provider = read("Source/Latebrake/Private/AI/RivalJunctionConflictPace.cpp")
        cls.cmake = read("Tests/Standalone/CMakeLists.txt")

    def test_existing_adjudication_and_emergency_and_tactical_priority(self):
        tick = self.actor.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        order = (
            "RivalGateTrace.Sample(", "Route.ObserveVerifiedGate(",
            "Mode->ObserveRivalVerifiedGate();", "VerifiedTurnHandoff.OnVerifiedGate(",
            "Route.ReportRecoveryResult(", "VerifiedTurnHandoff.Observe({",
            "YieldRivalToPlayer(", "FollowingBrakeHold.Apply(", "ResolveRivalPassTraffic(",
            "ObstructionHistory.Observe(", "RoadEdgeReentry.Apply(", "RearCourtesy.Apply(",
            "ObstructionHistory.ApplyHandback(", "JunctionConflictPace.Apply(",
            "ModerateRivalYawRate(", "SpinThrottleGuard.Apply(",
        )
        points = [tick.index(a) for a in order]
        self.assertEqual(points, sorted(points))
        self.assertIn("bCourtesyPriorityBlocked || RearCourtesy.OwnsLane() ||", tick)
        self.assertIn("Observation.Advanced\n", tick)
        self.assertEqual(tick.count("Mode->ObserveRivalVerifiedGate();"), 1)

    def test_model_uses_actual_dual_support_observed_placement_and_qualified_brake(self):
        self.assertIn("Player->GetGroundContactReadout()", self.actor)
        self.assertIn("PlayerRoad.Live && PlayerRoad.QualifiedProbes >= 2", self.actor)
        self.assertIn("!Player->GetSurfaceTraction().IsOffPavement()", self.actor)
        self.assertIn("LocalTrafficSnapshot, ObservedPlayerPlacement, bJunctionPairQualified",
                      self.actor)
        for marker in ("PlannedCollisionBlock(road.Slab)", "SharedAsphalt(",
                       "FleetLanePoseFitsSlab", "s.SafeDeceleration",
                       "SweepPlanarFootprints(", "std::max({self.Start, other.Start, swept.EntrySeconds})",
                       "std::min({self.End, other.End, swept.ExitSeconds})", "soon > until",
                       "s.Sequence <= Sequence", "Continuous(LastPlayer", "conflict.AcquireAllowed"):
            self.assertIn(marker, self.provider)

    def test_only_throttle_cap_arcade_passthrough_and_real_provider_binding(self):
        for forbidden in ("ObserveVerifiedGate", "SetActorLocation", "TryRecoverTo",
                          "Steering =", ".Brake =", "SetAutonomousControls"):
            self.assertNotIn(forbidden, self.provider)
        self.assertIn("return Output(command, Phase::Legacy);", self.provider)
        self.assertIn("std::min(cap, command.Throttle)", self.provider)
        self.assertIn("RivalJunctionConflictPace.cpp", self.cmake)
