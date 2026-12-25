"""Static integration assertions; no claim about measured physical contact."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class RivalPassReturnBindingTests(unittest.TestCase):
    def test_optional_lane_request_stays_between_legacy_and_safety_authority(self):
        pawn = read("Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp")
        header = read("Source/Latebrake/Public/AI/LatebrakeRivalCar.h")
        tick = pawn.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        order = (
            "Route.ObserveVerifiedGate(", "const latebrake::RivalPassSample PassSample{",
            "StraightPassAssist.Apply(Command, PassSample)",
            "PassReturn.Apply(Command, LegacyPassing, {PassSample,",
            "const latebrake::PilotCommand SafePassCommand = Passing.Command;",
            "YieldRivalToPlayer(", "FollowingBrakeHold.Apply(", "ResolveRivalPassTraffic(",
        )
        self.assertEqual([tick.index(name) for name in order],
                         sorted(tick.index(name) for name in order))
        self.assertIn("RivalPassReturnStrategy PassReturn;", header)
        self.assertIn("GetHandlingMode() == ELatebrakeHandlingMode::SimulationInspired", tick)
        abort = tick.split("if (PassResolution.AbortPassing)", 1)[1].split(
            "const latebrake::PilotCommand FollowingCommand", 1)[0]
        self.assertIn("PassReturn.Cancel();", abort)

    def test_policy_does_not_mutate_physical_game_and_tests_link_production(self):
        policy = read("Source/Latebrake/Private/AI/RivalPassReturnStrategy.cpp")
        cmake = read("Tests/Standalone/CMakeLists.txt")
        for forbidden in ("AddForce(", "SetActorLocation(", "ObserveVerifiedGate(",
                          "AwardCredits(", "SpawnActor(", "GetWorld("):
            self.assertNotIn(forbidden, policy)
        self.assertIn("add_latebrake_portable_research_test(RivalPassReturnStrategy)", cmake)
        self.assertIn("../../Source/Latebrake/Private/AI/RivalPassReturnStrategy.cpp", cmake)


if __name__ == "__main__":
    unittest.main()
