"""Actual source path: the existing one brake actuator may use a measured tangent."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class SimulationBrakeGradeBindingTests(unittest.TestCase):
    def test_simulation_gate_keeps_original_planar_fallback_and_single_force(self):
        pawn = read("Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp")
        scope = pawn.split("void ALatebrakeCarPawn::Tick(", 1)[1].split(
            "void ALatebrakeCarPawn::ApplySignalLights(", 1)[0]
        n = scope.index("FVector BrakeDirection = Forward;")
        k = scope.index("BrakeGradeController.Advance(", n)
        s = scope.index("BrakeControlSpeed = GradeBrake.Tangent.LongitudinalCmPerSecond;", k)
        cap = scope.index("CalculateGripLimitedBraking(", s)
        rotor = scope.index("SimulationBrakes.Propose(", cap)
        applied = scope.index("Chassis->AddForce(BrakeDirection *", rotor)
        self.assertEqual([n,k,s,cap,rotor,applied], sorted([n,k,s,cap,rotor,applied]))
        self.assertIn("double BrakeControlSpeed = static_cast<double>(LongitudinalSpeed);", scope[n:k])
        self.assertIn("if (bUseSimulationAxleBrakes)", scope[n:k])
        self.assertIn("if (GradeBrake.UseRoadTangent)", scope[k:s])
        self.assertIn("GroundSample, BrakeGradeNormals, Forward.X, Forward.Y", scope[k:s])
        self.assertIn("GroundSample, PhysicalBraking, BrakeControlSpeed,", scope[rotor:applied])
        self.assertIn("!BrakeProfile.HandbrakeActive && IsLocallyControlled()", scope[:n])
        self.assertIn("static_cast<float>(PhysicalBraking.ForwardForce) *", scope[applied:])
        self.assertEqual(scope.count("Chassis->AddForce(BrakeDirection *"), 1)
        self.assertNotIn("GravityAlongTangentCmPerSecondSquared", scope)

    def test_engine_neutral_real_measurement_and_target_link(self):
        policy = read("Source/Latebrake/Private/Vehicles/SimulationBrakeGrade.cpp")
        cmake = read("Tests/Standalone/CMakeLists.txt")
        self.assertIn("EvaluateChassisGroundContact(", policy)
        self.assertIn("MeasureBrakeRoadTangent(", policy)
        self.assertNotIn("AddForce(", policy)
        self.assertNotIn("SetPhysicsLinearVelocity(", policy)
        self.assertIn("add_latebrake_portable_research_test(SimulationBrakeGrade)", cmake)
        self.assertIn("../../Source/Latebrake/Private/Vehicles/SimulationBrakeGrade.cpp", cmake)


if __name__ == "__main__":
    unittest.main()
