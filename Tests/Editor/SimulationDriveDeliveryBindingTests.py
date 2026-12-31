"""Source-bound drivetrain composition, not observed engine or Chaos output."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class SimulationDriveDeliveryBindingTests(unittest.TestCase):
    def test_transmission_and_measured_contact_precede_existing_force_budget(self):
        pawn = (ROOT / "Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp").read_text(encoding="utf-8")
        tick = pawn.split("void ALatebrakeCarPawn::Tick(", 1)[1]
        order = ("AutomaticTransmissionState TransmissionFrame =", "SimulationDrive.Advance(",
                 "GearAwareMotorPowerFactor(", "DriveDelivery.DeliveryFactor", "RearTractionCeiling =",
                 "GroundContact.ContactTractionScale, RearTractionCeiling, false")
        self.assertEqual([tick.index(x) for x in order], sorted(tick.index(x) for x in order))
        self.assertIn("bUseSimulationDrive = bUseSimulationSurface;", tick)
        self.assertIn("bUseSimulationSurface = !bArcade && IsLocallyControlled() &&\n"
                      "        Cast<APlayerController>(GetController()) != nullptr;", tick)
        self.assertIn("GroundSample, TransmissionFrame, static_cast<double>(LongitudinalSpeed)", tick)
        self.assertIn("FMath::Min(Transfer.RearDriveScale, DriveDelivery.RearTractionLimit)", tick)
        self.assertIn("GearPowerFactor *= static_cast<float>(Cap.ForceScale);", tick)

    def test_standalone_solves_policy_only_not_engine_side_effects(self):
        source = (ROOT / "Source/Latebrake/Private/Vehicles/SimulationDriveDelivery.cpp").read_text(encoding="utf-8")
        cmake = (ROOT / "Tests/Standalone/CMakeLists.txt").read_text(encoding="utf-8")
        for forbidden in ("AddForce(", "SetActorLocation(", "GetWorld(", "CoreMinimal.h"):
            self.assertNotIn(forbidden, source)
        self.assertIn("add_latebrake_portable_research_test(SimulationDriveDelivery)", cmake)
        self.assertIn("../../Source/Latebrake/Private/Vehicles/SimulationDriveDelivery.cpp", cmake)


if __name__ == "__main__":
    unittest.main()
