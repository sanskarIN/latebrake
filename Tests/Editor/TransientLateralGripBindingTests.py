"""Verify the player actually consumes the transient lateral force policy."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2] / "Source/Latebrake"


class TransientLateralGripBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.pawn = (ROOT / "Private/Vehicles/LatebrakeCarPawn.cpp").read_text(encoding="utf-8")
        cls.header = (ROOT / "Public/Vehicles/LatebrakeCarPawn.h").read_text(encoding="utf-8")

    def method(self, start, end):
        return self.pawn.split(start, 1)[1].split(end, 1)[0]

    def test_policy_is_between_friction_circle_and_actual_chaos_force(self):
        tick = self.method(
            "void ALatebrakeCarPawn::Tick(float DeltaSeconds)",
            "bool ALatebrakeCarPawn::IsRacePhysicsReady() const",
        )
        result = tick.index("LateralGripResponse.Observe({")
        budget = tick.index("latebrake::CalculateLateralGripForce({")
        braking = tick.index("latebrake::CalculateGripLimitedBraking({")
        dispatch = tick.index("Chassis->AddForce(Right *")
        apply = tick.index("static_cast<float>(LateralForce.RightForce)", dispatch)
        self.assertLess(braking, budget)
        self.assertLess(budget, result)
        self.assertLess(result, apply)
        self.assertIn("PhysicalBraking.DecelerationCmPerSecondSquared", tick[budget:result])
        self.assertIn("SteadyLateralForce, !bArcade, GroundContact.HasDriveContact", tick[result:apply])
        self.assertIn("BrakeProfile.HandbrakeActive", tick[result:apply])
        self.assertIn("if (!LateralForce.Valid)", tick[result:apply])
        self.assertIn("NeutralizeMotionWhenDrivingBlocked();", tick[result:apply])
        self.assertIn("Chassis->AddForce(Right *", tick[result:apply])
        self.assertIn("ContactTractionScale", tick[apply:apply + 130])

    def test_transient_memory_cannot_survive_input_or_physics_interruptions(self):
        inputs = self.method(
            "void ALatebrakeCarPawn::ClearDriverInputs()",
            "void ALatebrakeCarPawn::NeutralizeMotionWhenDrivingBlocked()",
        )
        self.assertIn("LateralGripResponse.Suspend();", inputs)
        neutral = self.method(
            "void ALatebrakeCarPawn::NeutralizeMotionWhenDrivingBlocked()",
            "void ALatebrakeCarPawn::ThrottleInput(",
        )
        self.assertIn("ClearDriverInputs();", neutral)
        recovery = self.method("bool ALatebrakeCarPawn::TryRecoverTo(", "\nvoid ")
        self.assertLess(recovery.index("ClearDriverInputs();"), recovery.index("if (Chassis->IsSimulatingPhysics())"))
        blocks = self.method(
            "if (!Chassis->IsSimulatingPhysics() || !FMath::IsFinite(DeltaSeconds)",
            "const bool bArcade = HandlingMode",
        )
        self.assertIn("LateralGripResponse.Suspend();", blocks)
        self.assertIn("TireCondition.ReplaceAtPit();\n        LateralGripResponse.Suspend();", self.pawn)
        self.assertIn("LateralGripResponse.Suspend(); TireCondition.Reset();", self.header)

    def test_handling_mode_remains_arcade_by_default(self):
        self.assertIn("HandlingMode = ELatebrakeHandlingMode::Arcade;", self.header)
        for method in ("SelectArcade", "SelectSimulation"):
            selection = self.method(f"void ALatebrakeCarPawn::{method}()", "\nvoid ")
            self.assertIn("LateralGripResponse.Suspend();", selection)


if __name__ == "__main__":
    unittest.main()
