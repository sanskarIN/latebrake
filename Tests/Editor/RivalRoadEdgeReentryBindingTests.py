"""Shallow re-entry uses existing contact and authored clearances without owning the race."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class RivalRoadEdgeReentryBindingTests(unittest.TestCase):
    def test_accepted_contact_then_reentry_then_existing_yaw_and_spin(self):
        pawn = (ROOT / "Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp").read_text(encoding="utf-8")
        tick = pawn.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        ordered = ("RivalGateTrace.Sample(", "Route.ObserveVerifiedGate(",
                   "if (Observation.NeedsRecovery)", "YieldRivalToPlayer(HeadwayCommand, {",
                   "ResolveRivalPassTraffic(", "ReentrySupport = GetGroundContactReadout()",
                   "RoadEdgeReentry.Apply(", "ModerateRivalYawRate(FollowingCommand",
                   "SpinThrottleGuard.Apply(")
        offsets = [tick.index(m) for m in ordered]
        self.assertEqual(offsets, sorted(offsets))
        self.assertIn("ReentrySupport.QualifiedProbes, ReentrySupport.Live", tick)
        self.assertIn("GetSurfaceTraction().HasValidSample(), GetSurfaceTraction().IsOffPavement()", tick)
        self.assertIn("bAllowOpponentTactics && !PassResolution.AbortPassing", tick)
        self.assertGreaterEqual(tick.count("RoadEdgeReentry.Reset();"), 4)

    def test_physically_authored_bounds_and_provider_link(self):
        provider = (ROOT / "Source/Latebrake/Private/AI/RivalRoadEdgeReentry.cpp").read_text(encoding="utf-8")
        cmake = (ROOT / "Tests/Standalone/CMakeLists.txt").read_text(encoding="utf-8")
        for evidence in ("!s.Simulation", "sample.GroundProbes < 2",
                         "PlannedCollisionBlock(i)", "CollisionBlockStyle::Ground",
                         "CollisionBlockStyle::Barrier", "FleetLanePoseFitsSlab({target",
                         "PlayerCorridorMayConflict", "ConfirmReturnSeconds",
                         "if (command.Brake || command.Arrived)"):
            self.assertIn(evidence, provider)
        for forbidden in ("TryRecoverTo(", "SetActorLocation", "GetRace(",
                          "ObserveVerifiedGate(", "AddForce("):
            self.assertNotIn(forbidden, provider)
        self.assertIn("add_latebrake_portable_research_test(RivalRoadEdgeReentry)", cmake)
        self.assertIn("../../Source/Latebrake/Private/AI/RivalRoadEdgeReentry.cpp", cmake)


if __name__ == "__main__":
    unittest.main()
