"""Source wiring only: not a native Unreal render or packaged-build test."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class TreadedWheelMeshBindingTests(unittest.TestCase):
    def test_cached_runtime_mesh_and_platform_budgets(self):
        pawn = (ROOT / "Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp").read_text()
        self.assertIn('#include "Vehicles/TreadedWheelMesh.h"', pawn)
        init = pawn.split("void ALatebrakeCarPawn::InitializeDetailedWheelMeshes()", 1)[1].split(
            "void ALatebrakeCarPawn::ApplyWheelVisualPose()", 1)[0]
        self.assertIn("#if PLATFORM_ANDROID", init)
        self.assertIn("static const wm::Mesh Mesh = wm::BuildProductionWheel(wm::Quality::Compact);", init)
        self.assertIn("static const wm::Mesh Mesh = wm::BuildProductionWheel(wm::Quality::Standard);", init)
        self.assertEqual(pawn.count("BuildProductionWheel("), 2)
        self.assertIn("VertexColors, Tangents, false, false);", init)
        self.assertIn("if (!Mesh.Valid || DetailedWheels.Num() != 4)", init)
        self.assertIn("Wheels[Index]->SetVisibility(!bComplete, false);", init)
        self.assertIn("Detail->ClearAllMeshSections();", init)

    def test_geometry_does_not_own_vehicle_physics(self):
        policy = (ROOT / "Source/Latebrake/Public/Vehicles/TreadedWheelMesh.h").read_text()
        for term in ("auto out=Build(quality);", "tire=BuildTreadSurface(quality);",
                     "out.Valid=Validate(out);", "if(mesh.Valid)return mesh;", "return Build(quality);"):
            self.assertIn(term, policy)
        for forbidden in ("AddForce(", "AddTorque(", "SetPhysics", "SaveRecords(", "PassCheckpoint("):
            self.assertNotIn(forbidden, policy)

    def test_strict_portable_test_registration(self):
        cmake = (ROOT / "Tests/Standalone/CMakeLists.txt").read_text()
        start = cmake.index("add_executable(latebrake_treaded_wheel_mesh_tests")
        end = cmake.index("add_test(NAME TreadedWheelMesh", start)
        target = cmake[start:end]
        for term in ("TreadedWheelMeshTests.cpp", "cxx_std_20", "/W4 /WX", "-Wpedantic -Werror"):
            self.assertIn(term, target)


if __name__ == "__main__":
    unittest.main()
