"""Source-level proof of actual player yaw composition, not a measured Chaos test."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class SimulationSteeringAuthorityBindingTests(unittest.TestCase):
    def test_local_simulation_scope_and_legacy_handbrake_unchanged(self):
        pawn = read("Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp")
        tick = pawn.split("void ALatebrakeCarPawn::Tick(", 1)[1].split(
            "void ALatebrakeCarPawn::ApplySignalLights(", 1)[0]
        match = re.search(r"const bool bUseSimulationSteering =\s*([^;]+);", tick)
        self.assertIsNotNone(match)
        self.assertEqual(match.group(1), "bUseSimulationSurface && !BrakeProfile.HandbrakeActive")
        self.assertIn("double SteeringBudgetFactor = 1.0;", tick)
        self.assertIn("bArcade, !bUseSimulationSteering && Surface.OffPavement", tick)
        self.assertIn("SteeringGripController.Suspend();", tick)
        self.assertIn("AssistedSteering * SteeringAuthority * SteerDirection", tick)

    def test_same_frame_brake_plan_and_old_whole_contact_remain_in_series(self):
        pawn = read("Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp")
        tick = pawn.split("void ALatebrakeCarPawn::Tick(", 1)[1]
        markers = ("SimulationBrakes.Propose(", "PlannedYaw =", "SteeringGripController.Advance(",
                   "SteeringBudget.MeanAuthority", "PlannedYaw.TorqueZ * SteeringBudgetFactor",
                   "Chassis->AddTorqueInRadians(", "TurnTorque * ContactTractionScale")
        self.assertEqual([tick.index(x) for x in markers], sorted(tick.index(x) for x in markers))
        section = tick[tick.index("SteeringGripController.Advance("):tick.index("SteeringBudget.MeanAuthority")]
        for measured in ("GroundSample, GetTeleportRevision()", "Transfer.FrontWeightFraction",
                         "SimulationTires.FrontGripMultiplier", "AxleBrakePlan.Front.SupportingProbes",
                         "AxleBrakePlan.Front.CapacityForce, AxleBrakePlan.Front.AppliedForce"):
            self.assertIn(measured, section)
        self.assertEqual(tick.count("TurnTorque * ContactTractionScale"), 1)

    def test_portable_target_links_real_provider_without_chaos_mutation(self):
        source = read("Source/Latebrake/Private/Vehicles/SimulationSteeringAuthority.cpp")
        cmake = read("Tests/Standalone/CMakeLists.txt")
        self.assertIn("EvaluateChassisGroundContact(", source)
        for expression in ("AddForce(", "AddTorqueInRadians(", "GetWorld(", "SetActorLocation("):
            self.assertNotIn(expression, source)
        self.assertIn("add_latebrake_portable_research_test(SimulationSteeringAuthority)", cmake)
        self.assertIn("../../Source/Latebrake/Private/Vehicles/SimulationSteeringAuthority.cpp", cmake)


if __name__ == "__main__":
    unittest.main()
