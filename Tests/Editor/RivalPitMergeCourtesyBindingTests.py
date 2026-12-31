"""Ensure the direct provider gets existing measured traffic and no service authority."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class RivalPitMergeCourtesyBindingTests(unittest.TestCase):
    def test_local_merge_cap_is_after_headway_and_before_real_emergency_braking(self):
        pawn = (ROOT / "Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp").read_text(encoding="utf-8")
        tick = pawn.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        markers = (
            "Route.ObserveVerifiedGate(",
            "if (Observation.NeedsRecovery)",
            "latebrake::RivalLocalHeadwaySample LocalTrafficSnapshot{",
            "PassReturn.Apply(",
            "LocalHeadway.Apply(SafePassCommand, LocalTrafficSnapshot)",
            "PitMergeCourtesy.Apply(FollowingPacedCommand, LocalTrafficSnapshot)",
            "YieldRivalToPlayer(HeadwayCommand, {",
            "ResolveRivalPassTraffic(",
        )
        offsets = [tick.index(mark) for mark in markers]
        self.assertEqual(offsets, sorted(offsets))
        self.assertGreaterEqual(tick.count("PitMergeCourtesy.Reset();"), 4)
        self.assertIn("const latebrake::PilotCommand HeadwayCommand = !bAllowOpponentTactics", tick)

    def test_actual_pit_geometry_and_world_motion_only(self):
        policy = (ROOT / "Source/Latebrake/Private/AI/RivalPitMergeCourtesy.cpp").read_text(encoding="utf-8")
        cmake = (ROOT / "Tests/Standalone/CMakeLists.txt").read_text(encoding="utf-8")
        for marker in (
            "FleetLanePoseFitsSlab({RacePitBay, straight.Heading}, straight.Slab)",
            "IsInRacePitBay(s.Leader.Position.X, s.Leader.Position.Y)",
            "s.Sequence <= Sequence",
            "measuredX - expectedX, measuredY - expectedY",
            "ClipFleetPassAxis(ahead",
            "ClipFleetPassAxis(player.Side - rival.Side",
            "command.Throttle = std::min(command.Throttle, cap)",
        ):
            self.assertIn(marker, policy)
        for forbidden in ("TryRecoverTo(", "ObserveVerifiedGate(", "command.Brake =",
                          "command.Steering =", "GetRace(", "Repair(",
                          "RacePitService.Observe("):
            self.assertNotIn(forbidden, policy)
        self.assertIn("add_latebrake_portable_research_test(RivalPitMergeCourtesy)", cmake)
        self.assertIn("../../Source/Latebrake/Private/AI/RivalPitMergeCourtesy.cpp", cmake)


if __name__ == "__main__":
    unittest.main()
