"""Source-only proof that live traces feed the optional Simulation surface policy."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


def read(name):
    return (ROOT / name).read_text(encoding="utf-8")


class SimulationSurfaceBindingTests(unittest.TestCase):
    def test_actual_hit_xy_and_epoch_qualify_only_local_simulation(self):
        pawn = read("Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp")
        tick = pawn.split("void ALatebrakeCarPawn::Tick(", 1)[1]
        order = ("bUseSimulationSurface = !bArcade && IsLocallyControlled()",
                 "Hit.ImpactPoint.X", "Hit.ImpactPoint.Y", "EvaluateChassisGroundContact(",
                 "GetPhysicsAngularVelocityInRadians()", "SimulationSurface.Advance(", "CalculateProgressiveRoadLoad(")
        self.assertEqual([tick.index(x) for x in order], sorted(tick.index(x) for x in order))
        self.assertIn("Cast<APlayerController>(GetController()) != nullptr", tick)
        self.assertIn("GroundSample, SurfacePoints, static_cast<double>(Speed),\n"
                      "            GetTeleportRevision(), AngularVelocity.Z", tick)
        self.assertIn("QualifiedRollingScale = SimulationTires.RollingResistanceMultiplier", tick)
        self.assertIn("bArcade, Surface.OffPavement}, QualifiedRollingScale", tick)

    def test_differential_brake_and_motor_caps_never_bypass_whole_chassis(self):
        pawn = read("Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp")
        self.assertIn("FMath::Min(Transfer.RearDriveScale, DriveDelivery.RearTractionLimit)", pawn)
        self.assertIn("GroundContact.ContactTractionScale * FMath::Min(", pawn)
        self.assertIn("SimulationTires.RearGripRelativeCeiling,", pawn)
        self.assertIn("ThermalTires.RearGripRelativeCeiling))", pawn)
        self.assertIn("grip, GroundContact.ContactTractionScale, RearTractionCeiling, false", pawn)
        self.assertIn("GearPowerFactor *= static_cast<float>(Cap.ForceScale);", pawn)
        self.assertIn("SimulationTires.FrontGripMultiplier", pawn)
        self.assertIn("SimulationTires.RearGripMultiplier", pawn)
        cmake = read("Tests/Standalone/CMakeLists.txt")
        self.assertIn("add_latebrake_portable_research_test(SimulationSurfaceResponse)", cmake)
        self.assertIn("../../Source/Latebrake/Private/Vehicles/SimulationSurfaceResponse.cpp", cmake)
        self.assertIn("../../Source/Latebrake/Private/Vehicles/SimulationAxleBrakes.cpp", cmake)


if __name__ == "__main__":
    unittest.main()
