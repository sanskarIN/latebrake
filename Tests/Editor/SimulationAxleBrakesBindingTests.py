"""Source-bound checks, not claims of recorded Chaos force at runtime."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]


def load(name):
    return (ROOT / name).read_text(encoding='utf-8')


class SimulationAxleBrakesBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.pawn = load('Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp')
        cls.pawn_h = load('Source/Latebrake/Public/Vehicles/LatebrakeCarPawn.h')
        cls.physics = load('Source/Latebrake/Private/Vehicles/SimulationAxleBrakes.cpp')
        cls.cmake = load('Tests/Standalone/CMakeLists.txt')

    def test_player_simulation_service_only_and_existing_brake_authority(self):
        gate = re.search(r'const bool bUseSimulationAxleBrakes = ([^;]+);', self.pawn).group(1)
        for scope in ('!bArcade', '!BrakeProfile.HandbrakeActive', 'IsLocallyControlled()',
                      'Cast<APlayerController>(GetController()) != nullptr'):
            self.assertIn(scope, gate)
        self.assertIn('latebrake::SimulationAxleBrakes SimulationBrakes;', self.pawn_h)
        position = self.pawn.index('AxleBrakePlan = SimulationBrakes.Propose(')
        section = self.pawn[position:self.pawn.index('PhysicalBraking = AxleBrakePlan.ChassisRequest;',
                                                     position)]
        self.assertIn("double BrakeControlSpeed = static_cast<double>(LongitudinalSpeed);", self.pawn)
        self.assertIn("if (GradeBrake.UseRoadTangent)", self.pawn)
        self.assertIn("BrakeControlSpeed = GradeBrake.Tangent.LongitudinalCmPerSecond;", self.pawn)
        for measured in ("GroundSample", "PhysicalBraking", "BrakeControlSpeed", "Mass",
                         'Transfer.FrontWeightFraction', 'Transfer.HasEstimate'):
            self.assertIn(measured, section)
        self.assertLess(position, self.pawn.index('CalculateLateralGripForce(', position))

    def test_one_force_before_acceptance_and_exact_scale(self):
        position = self.pawn.index('double SubmittedBrakeForce = 0.0;')
        update = self.pawn[position:self.pawn.index('// Neutral throttle', position)]
        self.assertEqual(update.count('Chassis->AddForce('), 1)
        self.assertIn('GroundContact.HasDriveContact', update)
        self.assertLess(update.index('Chassis->AddForce('), update.index('SimulationBrakes.CommitSubmitted('))
        self.assertIn('AxleBrakePlan.Receipt, SubmittedBrakeForce', update)
        self.assertIn('static_cast<float>(PhysicalBraking.ForwardForce)) * ContactTractionScale', update)
        self.assertIn('SimulationBrakes.RejectUnsubmitted(AxleBrakePlan.Receipt)', update)

    def test_no_engine_substitution_and_production_translation_unit_linked(self):
        self.assertNotIn('CoreMinimal.h', self.physics)
        self.assertNotIn('AddForce(', self.physics)
        self.assertIn('add_latebrake_portable_research_test(SimulationAxleBrakes)', self.cmake)
        self.assertIn('../../Source/Latebrake/Private/Vehicles/SimulationAxleBrakes.cpp', self.cmake)


if __name__ == '__main__':
    unittest.main()
