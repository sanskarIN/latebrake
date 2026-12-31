"""Source routing checks for independently linked providers; no Chaos runtime."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class DirectionPitEpochBindingTests(unittest.TestCase):
    def test_opponent_reacquisition_gates_optional_pit_not_emergency_yield(self):
        rival = read("Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp")
        lane = rival.split("const uint64 ObservedPlayerPlacement =", 1)[1]
        tokens = (
            "Player->GetTeleportRevision()",
            "const auto TrafficEpoch = OpponentEpoch.Observe({",
            "ObservedPlayerActor, ObservedPlayerPlacement,",
            "if (TrafficEpoch.ResetTrafficMemory)",
            "ResetOpponentTrafficMemory();",
            "!Reapproach.Reapproaching && TrafficEpoch.AllowOptionalTraffic",
            "PassIntent.Apply(Command, ProposedPass, LocalTrafficSnapshot",
            "LocalHeadway.Apply(SafePassCommand, LocalTrafficSnapshot)",
            "PitMergeCourtesy.Apply(FollowingPacedCommand, LocalTrafficSnapshot)",
            "YieldRivalToPlayer(HeadwayCommand, {",
        )
        indices = [lane.index(token) for token in tokens]
        self.assertEqual(indices, sorted(indices))
        self.assertIn("!bAllowOpponentTactics\n        ? FollowingPacedCommand", lane)
        self.assertNotIn("SimulationDirection", rival)

    def test_local_service_priority_and_same_direction_receipt_before_force(self):
        pawn = read("Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp")
        tick = pawn.split("void ALatebrakeCarPawn::Tick(", 1)[1]
        self.assertIn("if (bUseSimulationSurface)\n    {\n        DirectionPlan = DirectionChange.Advance(", tick)
        self.assertIn("GetTeleportRevision(), LongitudinalSpeed, Speed, Mass", tick)
        self.assertIn("ThermalTires.RearGripRelativeCeiling), bEffectiveBraking", tick)
        tokens = (
            "DirectionPlan = DirectionChange.Advance(",
            "DirectionPlan.Brake.WholeBodyBudgetDeceleration",
            "DirectionPlan.AllowsPropulsion() && ImpactDrive.AllowsPropulsion &&\n                LaunchFrame.AllowsPropulsion ? static_cast<double>(EffectiveThrottle) : 0.0",
            "? DirectionPlan.AllowsPropulsion() && ImpactDrive.AllowsPropulsion &&\n                LaunchFrame.AllowsPropulsion && SpeedLimitPlan.Valid &&",
            "Chassis->AddForce(Forward * static_cast<float>(DirectionPlan.Brake.ForwardForce));",
        )
        indices = [tick.index(token) for token in tokens]
        self.assertEqual(indices, sorted(indices))
        self.assertEqual(tick.count(tokens[-1]), 1)
        self.assertNotIn("OpponentEpoch", pawn)

    def test_standalone_entries_link_actual_providers_once(self):
        cmake = read("Tests/Standalone/CMakeLists.txt")
        for name, scope in (("SimulationDirectionChange", "Vehicles"),
                            ("RivalOpponentEpoch", "AI"), ("RivalPitMergeCourtesy", "AI")):
            token = "add_latebrake_portable_research_test(" + name + ")"
            self.assertEqual(cmake.count(token), 1)
            block = cmake.split(token, 1)[1].split(")", 1)[0]
            self.assertIn("../../Source/Latebrake/Private/" + scope + "/" + name + ".cpp", block)
            if scope == "Vehicles":
                self.assertIn("SimulationDriveDelivery.cpp", block)


if __name__ == "__main__":
    unittest.main()
