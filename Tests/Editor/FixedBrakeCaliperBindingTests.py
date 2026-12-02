"""Source-level stationary caliper contracts; not native UE qualification."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class FixedBrakeCaliperBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.pawn = (ROOT / "Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp").read_text()
        cls.header = (ROOT / "Source/Latebrake/Public/Vehicles/LatebrakeCarPawn.h").read_text()
        cls.cmake = (ROOT / "Tests/Standalone/CMakeLists.txt").read_text()

    def test_caliper_is_separate_noncolliding_chassis_child(self):
        self.assertIn('TArray<TObjectPtr<UProceduralMeshComponent>> FixedBrakeCalipers;', self.header)
        for name in ('FrontLeft', 'FrontRight', 'RearLeft', 'RearRight'):
            self.assertIn(f'TEXT("{name}BrakeCaliper")', self.pawn)
        for token in ('Caliper->SetupAttachment(Chassis);',
                      'Caliper->SetAbsolute(false, false, true);',
                      'Caliper->SetRelativeScale3D(FVector::OneVector);',
                      'Caliper->SetCollisionEnabled(ECollisionEnabled::NoCollision);',
                      'Caliper->SetGenerateOverlapEvents(false);',
                      'Caliper->SetSimulatePhysics(false);',
                      'Caliper->SetCanEverAffectNavigation(false);',
                      'Caliper->SetVisibility(false, false);',
                      'FixedBrakeCalipers.Add(Caliper);'):
            self.assertIn(token, self.pawn)
        self.assertNotIn('Caliper->SetupAttachment(Wheels[Index]);', self.pawn)

    def test_rotating_wheel_and_stationary_caliper_have_separate_transforms(self):
        pose = self.pawn.split('void ALatebrakeCarPawn::ApplyWheelVisualPose()', 1)[1].split(
            'void ALatebrakeCarPawn::UpdateWheelVisuals(', 1)[0]
        self.assertIn('const FQuat Visual = Steering * Base * Rolling;', pose)
        self.assertIn('Wheels[Index]->SetRelativeRotation(Visual.Rotator());', pose)
        self.assertIn('Caliper->SetRelativeRotation((Steering * Base).Rotator());', pose)
        self.assertIn('FixedBrakeCalipers.IsValidIndex(Index)', pose)
        self.assertNotIn('Caliper->SetRelativeRotation(Visual.Rotator());', pose)
        for forbidden in ('CreateMeshSection', 'AddForce(', 'AddTorque(', 'SetPhysicsLinearVelocity('):
            self.assertNotIn(forbidden, pose)

    def test_optional_startup_upload_and_transactional_visibility(self):
        init = self.pawn.split('void ALatebrakeCarPawn::InitializeDetailedWheelMeshes()', 1)[1].split(
            'void ALatebrakeCarPawn::ApplyWheelVisualPose()', 1)[0]
        for token in ('if (!bComplete || FixedBrakeCalipers.Num() != 4)',
                      'wm::BuildFixedBrakeCaliper(wm::Quality::Compact)',
                      'wm::BuildFixedBrakeCaliper(wm::Quality::Standard)',
                      'Caliper->SetRelativeLocation(Wheels[Index]->GetRelativeLocation());',
                      'CaliperColors, CaliperTangents, false, false);',
                      'Uploaded->bEnableCollision', 'bCalipersComplete = false;',
                      'Caliper->ClearAllMeshSections();',
                      'Caliper->SetVisibility(bCalipersComplete, false);', 'ApplyWheelVisualPose();'):
            self.assertIn(token, init)
        self.assertLess(init.index('Wheels[Index]->SetVisibility(!bComplete, false);'),
                        init.index('if (!bComplete || FixedBrakeCalipers.Num() != 4)'))
        self.assertEqual(self.pawn.count('BuildFixedBrakeCaliper('), 2)
        self.assertNotIn('CreateMeshSection', self.pawn.split(
            'void ALatebrakeCarPawn::ApplyWheelVisualPose()', 1)[1])
        for forbidden in ('AddForce(', 'AddTorque(', 'SetPhysicsLinearVelocity(', 'SaveRecords('):
            self.assertNotIn(forbidden, init)

    def test_portable_suite_registered(self):
        start = self.cmake.index('add_executable(latebrake_fixed_brake_caliper_tests')
        end = self.cmake.index('add_test(NAME FixedBrakeCaliper', start)
        for token in ('FixedBrakeCaliperMeshTests.cpp', 'cxx_std_20', '/W4 /WX', '-Wpedantic -Werror'):
            self.assertIn(token, self.cmake[start:end])


if __name__ == '__main__':
    unittest.main()
