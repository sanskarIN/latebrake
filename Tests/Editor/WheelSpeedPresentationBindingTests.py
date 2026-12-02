"""Source-only integration contracts. These do not compile Unreal or prove visual quality."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class WheelSpeedPresentationBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.pawn = (ROOT / 'Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp').read_text()
        cls.init = cls.pawn.split('void ALatebrakeCarPawn::InitializeDetailedWheelMeshes()', 1)[1].split(
            'void ALatebrakeCarPawn::ApplyWheelVisualPose()', 1)[0]
        cls.pose = cls.pawn.split('void ALatebrakeCarPawn::ApplyWheelVisualPose()', 1)[1].split(
            'void ALatebrakeCarPawn::UpdateWheelVisuals(', 1)[0]
        cls.motion = (ROOT / 'Source/Latebrake/Public/Vehicles/FourCornerVisualMotion.h').read_text()

    def test_optional_upload_is_startup_only_and_fails_atomically(self):
        for token in ('wm::BuildSweptWheelAlloy(wm::Quality::Compact)',
                      'wm::BuildSweptWheelAlloy(wm::Quality::Standard)',
                      'if (bComplete && SweepMesh.Valid)',
                      'if (!bMetal || !bBands)', 'ClearMeshSection(MetalSlot)',
                      'ClearMeshSection(BandSlot)', 'SetMeshSectionVisible(SectionIndex, false)',
                      'Uploaded->bEnableCollision'):
            self.assertIn(token, self.init)
        self.assertNotIn('CreateMeshSection_LinearColor', self.pose)
        self.assertNotIn('BuildSweptWheelAlloy', self.pose)

    def test_presentation_is_per_wheel_and_exclusive(self):
        for token in ('Pose.Sweep.Swept', 'Ready(SharpSlot)', 'Ready(MetalSlot)',
                      'Ready(BandSlot)', 'ShowIfChanged(SharpSlot, !bSwept)',
                      'ShowIfChanged(MetalSlot, bSwept)', 'ShowIfChanged(BandSlot, bSwept)',
                      'IsMeshSectionVisible(Slot) != bVisible'):
            self.assertIn(token, self.pose)
        self.assertNotIn('ShowIfChanged(0,', self.pose)
        self.assertNotIn('ShowIfChanged(2,', self.pose)

    def test_lifecycle_and_physics_isolation(self):
        self.assertIn('AdvanceWheelSweep(Poses[i].Sweep, rollingSpeed, sample.DeltaSeconds)', self.motion)
        self.assertIn('pose.Sweep = {};', self.motion)
        self.assertIn('void Reset() noexcept { Poses = {}; }', self.motion)
        for forbidden in ('AddForce(', 'AddTorque(', 'SetPhysicsLinearVelocity(',
                          'SetCollisionEnabled(', 'PassCheckpoint(', 'SaveRecords('):
            self.assertNotIn(forbidden, self.pose)
        self.assertIn('Caliper->SetRelativeRotation((Steering * Base).Rotator());', self.pose)

    def test_cmake_registration(self):
        cmake = (ROOT / 'Tests/Standalone/CMakeLists.txt').read_text()
        for token in ('WheelSpeedPresentationTests.cpp', 'NAME WheelSpeedPresentation',
                      'cxx_std_20', '/W4 /WX', '-Wall -Wextra -Wpedantic -Werror'):
            self.assertIn(token, cmake)


if __name__ == '__main__':
    unittest.main()
