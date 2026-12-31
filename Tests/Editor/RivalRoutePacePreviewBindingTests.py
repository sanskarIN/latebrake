"""Source-only order and physical-authority assertions for two-bend pace."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class RivalRoutePacePreviewBindingTests(unittest.TestCase):
    def test_shared_actual_sample_passes_between_difficulty_and_existing_grip_limits(self):
        pawn = read("Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp")
        tick = pawn.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        order = ("Route.ObserveVerifiedGate(", "ApplyRivalCornerBrakeEnvelope(Command, {",
                 "ApplyRivalDifficulty(", "RoutePacePreview.Apply(Command, {",
                 "GripPace.Apply(", "StraightPassAssist.Apply(Command, PassSample)",
                 "YieldRivalToPlayer(")
        self.assertEqual([tick.index(key) for key in order], sorted(tick.index(key) for key in order))
        clip = tick[tick.index("RoutePacePreview.Apply("):tick.index("GripPace.Apply(")]
        self.assertIn("BrakeForecast.SafeDecelerationCmPerSecondSquared, LateralGrip", clip)
        self.assertIn("BrakeForecast.Valid && bCornerPhysicsQualified && IsRacePhysicsReady()", clip)
        self.assertIn("ELatebrakeHandlingMode::SimulationInspired", clip)
        self.assertGreaterEqual(tick.count("RoutePacePreview.Reset();"), 3)

    def test_portable_binding_links_real_provider_and_cannot_award_progress(self):
        policy = read("Source/Latebrake/Private/AI/RivalRoutePacePreview.cpp")
        cmake = read("Tests/Standalone/CMakeLists.txt")
        self.assertIn("DescribeFleetIncomingStraight(", policy)
        for forbidden in ("AddForce(", "ObserveVerifiedGate(", "SetActorLocation(", "SaveGame",
                          "AwardCredits(", "GetWorld(", "SpawnActor("):
            self.assertNotIn(forbidden, policy)
        self.assertIn("add_latebrake_portable_research_test(RivalRoutePacePreview)", cmake)
        self.assertIn("../../Source/Latebrake/Private/AI/RivalRoutePacePreview.cpp", cmake)


if __name__ == "__main__":
    unittest.main()
