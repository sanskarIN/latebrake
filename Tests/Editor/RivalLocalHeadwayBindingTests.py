"""Headway applies only after an admitted pass and before physical safety limits."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class RivalLocalHeadwayBindingTests(unittest.TestCase):
    def test_single_real_leader_and_source_of_measured_brake_capacity(self):
        pawn = read("Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp")
        tick = pawn.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        keys = ("GetPlayerPawn(this, 0)", "Route.ObserveVerifiedGate(", "Player->GetVelocity()",
                "PassReturn.Apply(", "SafePassCommand = Passing.Command", "LocalHeadway.Apply(",
                "YieldRivalToPlayer(HeadwayCommand, {", "ResolveRivalPassTraffic(")
        self.assertEqual([tick.index(k) for k in keys], sorted(tick.index(k) for k in keys))
        call = tick[tick.index("LocalTrafficSnapshot{"):tick.index("YieldRivalToPlayer(HeadwayCommand, {")]
        self.assertIn("LocalHeadway.Apply(SafePassCommand, LocalTrafficSnapshot)", call)
        self.assertIn("BrakeForecast.SafeDecelerationCmPerSecondSquared", call)
        self.assertIn("LeaderActor, ++HeadwayObservationSequence", call)
        self.assertIn("ELatebrakeHandlingMode::SimulationInspired", call)
        self.assertIn("bPlayerReady && bCornerPhysicsQualified && BrakeForecast.Valid", call)
        self.assertGreaterEqual(tick.count("LocalHeadway.Reset();"), 4)

    def test_optional_policy_never_alters_route_tracking_or_world_and_links_production(self):
        policy = read("Source/Latebrake/Private/AI/RivalLocalHeadway.cpp")
        cmake = read("Tests/Standalone/CMakeLists.txt")
        self.assertIn("ClipFleetPassAxis(", policy)
        for word in ("AddForce(", "AwardCredits(", "SetActorLocation(", "ObserveVerifiedGate(",
                     "GetWorld(", "SpawnActor(", "command.Steering =", "command.Brake ="):
            self.assertNotIn(word, policy)
        self.assertIn("add_latebrake_portable_research_test(RivalLocalHeadway)", cmake)
        self.assertIn("../../Source/Latebrake/Private/AI/RivalLocalHeadway.cpp", cmake)


if __name__ == "__main__":
    unittest.main()
