"""Source contracts only: actual native transform/trace behavior needs UE QA."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class VisualSuspensionBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.pawn = (ROOT / 'Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp').read_text()
        cls.motion = (ROOT / 'Source/Latebrake/Public/Vehicles/FourCornerVisualMotion.h').read_text()
        cls.cmake = (ROOT / 'Tests/Standalone/CMakeLists.txt').read_text()
        cls.pose = cls.pawn.split('void ALatebrakeCarPawn::ApplyWheelVisualPose()', 1)[1].split(
            'void ALatebrakeCarPawn::UpdateWheelVisuals(', 1)[0]
        cls.update = cls.pawn.split('void ALatebrakeCarPawn::UpdateWheelVisuals(', 1)[1].split(
            'bool ALatebrakeCarPawn::IsRacePhysicsReady()', 1)[0]

    def test_probe_uses_fixed_mount_and_only_static_ground(self):
        for token in ('VisualSuspensionNominalMount(', 'Chassis->GetComponentTransform().TransformPosition(',
                      'FVector(Mount.X, Mount.Y, Mount.Z) / RootScale',
                      'NominalPoint + Up * latebrake::VisualSuspensionProbeAboveCm',
                      'NominalPoint - Up * latebrake::VisualSuspensionProbeBelowCm',
                      'VisualQuery.AddIgnoredActor(this)', 'ECC_WorldStatic, VisualQuery',
                      '!Hit.bStartPenetrating', 'GetCollisionObjectType() == ECC_WorldStatic',
                      'Hit.ImpactNormal.Z >= 0.65', 'FVector::DotProduct(Hit.ImpactNormal, Up)',
                      'GetPhysicsLinearVelocityAtPoint(NominalPoint)',
                      'WheelContinuity.Observe(DeltaSeconds, Points)',
                      'VisualSuspensionObservation::Airborne', 'WheelMotion.Advance(Sample)'):
            self.assertIn(token, self.update)
        self.assertEqual(self.update.count('LineTraceSingleByChannel('), 1)
        self.assertNotIn('Origin = Point +', self.update)
        self.assertNotIn('Wheels[Index]->GetComponentLocation()', self.update)
        self.assertNotIn('GetPhysicsLinearVelocityAtPoint(Point)', self.update)
        self.assertLess(self.update.index('WheelContinuity.Observe(DeltaSeconds, Points)'),
                        self.update.index('WheelMotion.Advance(Sample)'))

    def test_all_visible_parts_share_travel_without_shared_roll(self):
        for token in ('Mount.Z + Pose.SuspensionOffsetCm', 'Wheels[Index]->SetRelativeLocation(WheelCenter)',
                      'Caliper->SetRelativeLocation(WheelCenter)', 'Steering * Base * Rolling',
                      'Caliper->SetRelativeRotation((Steering * Base).Rotator())'):
            self.assertIn(token, self.pose)
        self.assertIn('Detail->SetupAttachment(Wheels[Index]);', self.pawn)
        self.assertIn('Spokes[Index]->SetupAttachment(Wheels[Index]);', self.pawn)
        self.assertIn('Caliper->SetupAttachment(Chassis);', self.pawn)
        self.assertNotIn('Caliper->SetRelativeRotation(Visual.Rotator())', self.pose)

    def test_observation_cannot_mutate_race_or_force_state(self):
        for token in ('AddForce(', 'AddTorque(', 'SetPhysicsLinearVelocity(', 'SetActorLocation(',
                      'LastGroundContact =', 'PassCheckpoint(', 'SaveRecords(', 'CreateMeshSection'):
            self.assertNotIn(token, self.pose + self.update)
        self.assertIn('void Reset() noexcept { Poses = {}; }', self.motion)
        suspend = self.motion.split('void Suspend() noexcept', 1)[1].split('Current() const', 1)[0]
        self.assertNotIn('SuspensionOffsetCm =', suspend)
        self.assertIn('Poses[i].SuspensionOffsetCm, sample.DeltaSeconds, sample.Suspension[i]', self.motion)

    def test_new_portable_suite_registered(self):
        for token in ('VisualSuspensionTravelTests.cpp', 'NAME VisualSuspensionTravel',
                      'cxx_std_20', '/W4 /WX', '-Wpedantic -Werror'):
            self.assertIn(token, self.cmake)


if __name__ == '__main__':
    unittest.main()
