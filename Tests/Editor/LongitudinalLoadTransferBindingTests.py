"""Player pawn source qualification; this does not execute Chaos."""
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[2] / "Source/Latebrake"


class LongitudinalLoadTransferBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.player = (ROOT / "Private/Vehicles/LatebrakeCarPawn.cpp").read_text(encoding="utf-8")
        cls.header = (ROOT / "Public/Vehicles/LatebrakeCarPawn.h").read_text(encoding="utf-8")
        cls.tick = cls.player.split("void ALatebrakeCarPawn::Tick(float DeltaSeconds)", 1)[1]
        cls.tick = cls.tick.split("bool ALatebrakeCarPawn::IsRacePhysicsReady() const", 1)[0]

    def test_live_measured_velocity_feeds_estimator_and_rival_is_not_its_authority(self):
        self.assertIn("latebrake::LongitudinalLoadTransfer LongitudinalTransfer;", self.header)
        start = self.tick.index("latebrake::LongitudinalTransferOutput Transfer{};")
        end = self.tick.index("const bool bUseSimulationAxleBrakes", start)
        section = self.tick[start:end]
        local, legacy = section.split("\n    else\n", 1)
        self.assertIn("if (bUseSimulationSurface)", local)
        self.assertIn("SimulationAxleLoad.Advance({\n"
                      "            GroundSample, GetTeleportRevision(), Velocity.X, Velocity.Y,\n"
                      "            Forward.X, Forward.Y}).Transfer;", local)
        self.assertIn("LongitudinalTransfer.Suspend();", local)
        self.assertNotIn("LongitudinalTransfer.Observe", local)
        self.assertIn("SimulationAxleLoad.Suspend();", legacy)
        self.assertIn("if (!bArcade)", legacy)
        self.assertIn("LongitudinalTransfer.Observe({\n"
                      "                static_cast<double>(DeltaSeconds), Velocity.X, Velocity.Y,\n"
                      "                Forward.X, Forward.Y, GroundContact})", legacy)
        self.assertIn("LongitudinalTransfer.Suspend();", legacy)
        self.assertNotIn("SimulationAxleLoad.Advance", legacy)
        self.assertNotIn("EffectiveThrottle", section)
        self.assertIn("HandlingMode = ELatebrakeHandlingMode::Arcade;", self.header)

    def test_existing_longitudinal_force_paths_use_one_budget_only_in_simulation(self):
        body = self.tick.split("latebrake::LongitudinalTransferOutput Transfer{};", 1)[1]
        start = body.index("if (!bArcade)\n        {\n            double motor")
        self.assertLess(start, body.index("const double totalRequest = motor"))
        start = self.tick.index("const double totalRequest = motor")
        end = self.tick.index("// Real planar resistance", start)
        packed = self.tick[start:end]
        self.assertIn("CombinedBoost.NitroExtra", packed)
        self.assertIn("DraftExtraForce > 0.0 ? DraftExtraForce", packed)
        self.assertIn("totalRequest, LateralForce.RightForce * ContactTractionScale", packed)
        self.assertIn("GroundContact.ContactTractionScale, RearTractionCeiling, false", packed)
        self.assertIn("FMath::Min(Transfer.RearDriveScale, DriveDelivery.RearTractionLimit)", body)
        self.assertEqual(packed.count("GearPowerFactor *= static_cast<float>(Cap.ForceScale)"), 1)
        self.assertEqual(packed.count("ImpactMotorScale * EngineMotorScale * GearPowerFactor);"), 2)
        base = packed.index("const FVector BaseMotorForce = Forward * DriveForce * EffectiveThrottle *")
        sent = packed.index("Chassis->AddForce(BaseMotorForce);", base)
        self.assertIn("ImpactMotorScale * EngineMotorScale * GearPowerFactor;", packed[base:sent])
        self.assertLess(packed.index("if (!Cap.Valid)"), packed.index("Chassis->AddForce(BaseMotorForce);"))
        self.assertIn("FrameStableDampingRate(3.0, DeltaSeconds)", packed)

    def test_interruptions_clear_estimate(self):
        controls = self.player.split("void ALatebrakeCarPawn::ClearDriverInputs()", 1)[1]
        self.assertIn("LongitudinalTransfer.Suspend();", controls.split("void ", 1)[0])
        reject = self.tick.split("if (!Chassis->IsSimulatingPhysics() ||", 1)[1]
        self.assertIn("LongitudinalTransfer.Suspend();", reject.split("const bool bArcade", 1)[0])
        recovery = self.player.split("bool ALatebrakeCarPawn::TryRecoverTo(", 1)[1]
        self.assertIn("ClearDriverInputs();", recovery.split("\nvoid ", 1)[0])


if __name__ == "__main__":
    unittest.main()
