"""Bindings for live pawn ordering and independent AI ownership; source only."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class SpeedPitIntakeBindingTests(unittest.TestCase):
    def test_single_real_speed_request_respects_other_brake_priority(self):
        pawn = (ROOT / "Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp").read_text(encoding="utf-8")
        tick = pawn.split("void ALatebrakeCarPawn::Tick(", 1)[1].split("\nvoid ALatebrakeCarPawn::", 1)[0]
        force = "Chassis->AddForce(FVector(SpeedLimitPlan.ForceX, SpeedLimitPlan.ForceY, 0.0));"
        sequence = ("DirectionPlan = DirectionChange.Advance(", "SpeedLimitPlan = SpeedAuthority.Advance(",
                    "RightGripForce, bEffectiveBraking || DirectionPlan.Brake.OpposingThrottle",
                    force, "Chassis->SetPhysicsLinearVelocity(FVector(Limited.X")
        positions = [tick.index(token) for token in sequence]
        self.assertEqual(positions, sorted(positions))
        self.assertEqual(tick.count(force), 1)
        self.assertIn("return;", tick[positions[3]:positions[4]])

    def test_real_maintenance_only_follows_single_policy_commit(self):
        pawn = (ROOT / "Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp").read_text(encoding="utf-8")
        tick = pawn.split("void ALatebrakeCarPawn::Tick(", 1)[1].split("\nvoid ALatebrakeCarPawn::", 1)[0]
        ordered = ("const auto PitContact = SimulationPit.Advance(",
                   "PitSample.StableGround = PitContact.Valid && PitContact.ParkedInterval;",
                   "PitSample.OutsideRearmAllowed = PitContact.Valid && PitContact.RearmAllowed;",
                   "PitSample.InsideVisitAllowed = PitContact.Valid && PitContact.VisitAllowed;",
                   "if (PitService.Observe(PitSample))", "CollisionDamage.RepairAtPit();",
                   "SimulationPit.ServiceCommitted();")
        positions = [tick.index(token) for token in ordered]
        self.assertEqual(positions, sorted(positions))
        self.assertEqual(tick.count("PitService.Observe("), 1)
        ai = (ROOT / "Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp").read_text(encoding="utf-8")
        self.assertNotIn("SimulationPit.Advance", ai)
        self.assertNotIn("SpeedAuthority.Advance", ai)


if __name__ == "__main__":
    unittest.main()
