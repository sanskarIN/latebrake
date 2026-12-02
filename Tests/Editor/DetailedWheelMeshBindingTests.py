"""Source-only detailed wheel binding contracts; not UE compilation or rendering."""
from pathlib import Path
import json
import unittest

ROOT = Path(__file__).resolve().parents[2]


class DetailedWheelMeshBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.pawn = (ROOT / "Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp").read_text()
        cls.header = (ROOT / "Source/Latebrake/Public/Vehicles/LatebrakeCarPawn.h").read_text()
        cls.build = (ROOT / "Source/Latebrake/Latebrake.Build.cs").read_text()
        cls.project = json.loads((ROOT / "Latebrake.uproject").read_text())
        cls.cmake = (ROOT / "Tests/Standalone/CMakeLists.txt").read_text()
        cls.init = cls.pawn.split("void ALatebrakeCarPawn::InitializeDetailedWheelMeshes()", 1)[1].split(
            "void ALatebrakeCarPawn::ApplyWheelVisualPose()", 1)[0]

    def test_components_follow_existing_wheel_pivots(self):
        for token in ("Detail->SetupAttachment(Wheels[Index]);",
                      "Detail->SetAbsolute(false, false, true);",
                      "Detail->SetRelativeScale3D(FVector::OneVector);",
                      "Detail->SetCollisionEnabled(ECollisionEnabled::NoCollision);",
                      "Detail->SetGenerateOverlapEvents(false);",
                      "Detail->SetSimulatePhysics(false);",
                      "Detail->SetCanEverAffectNavigation(false);",
                      "DetailedWheels.Add(Detail);"):
            self.assertIn(token, self.pawn)
        self.assertIn("TArray<TObjectPtr<UProceduralMeshComponent>> DetailedWheels;", self.header)

    def test_upload_once_with_render_only_sections(self):
        self.assertEqual(self.pawn.count("InitializeDetailedWheelMeshes();"), 1)
        self.assertIn("static const wm::Mesh Mesh", self.init)
        self.assertIn("VertexColors, Tangents, false, false);", self.init)
        self.assertIn("Uploaded->bEnableCollision", self.init)
        self.assertIn("Wheels[Index]->SetVisibility(!bComplete, false);", self.init)
        self.assertIn("Detail->ClearAllMeshSections();", self.init)
        self.assertIn("Detail->SetVisibility(bComplete, false);", self.init)
        self.assertNotIn("CreateMeshSection", self.pawn.split(
            "void ALatebrakeCarPawn::ApplyWheelVisualPose()", 1)[1])
        for forbidden in ("AddForce(", "AddTorque(", "SetPhysicsLinearVelocity(", "SaveRecords("):
            self.assertNotIn(forbidden, self.init)

    def test_runtime_plugin_and_strict_portable_target(self):
        self.assertIn('"ProceduralMeshComponent"', self.build)
        self.assertTrue(any(p["Name"] == "ProceduralMeshComponent" and p["Enabled"]
                            for p in self.project["Plugins"]))
        self.assertIn("DetailedWheelMeshTests.cpp", self.cmake)
        self.assertIn("NAME DetailedWheelMesh", self.cmake)
        self.assertIn("/W4 /WX", self.cmake)


if __name__ == "__main__":
    unittest.main()
