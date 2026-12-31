"""Prove live lane ownership and ordering, not compiled Chaos behavior."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class ImpactTurnCompositionBindingTests(unittest.TestCase):
    def test_one_qualified_hit_input_keeps_damage_and_motor_handback_separate(self):
        car = read("Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp")
        hit = car.split("void ALatebrakeCarPawn::HandleChassisHit(", 1)[1].split("\nvoid ", 1)[0]
        self.assertEqual(hit.count("CollisionDamage.ObserveImpact(DamageSample);"), 1)
        self.assertEqual(hit.count("ImpactRecovery.ObserveImpact(DamageSample);"), 1)
        self.assertLess(hit.index("CollisionDamage.ObserveImpact(DamageSample);"),
                        hit.index("ImpactRecovery.ObserveImpact(DamageSample);"))
        optional = hit.split("CollisionDamage.ObserveImpact(DamageSample);", 1)[1]
        for control in ("ELatebrakeHandlingMode::SimulationInspired", "IsLocallyControlled()",
                        "Cast<APlayerController>(GetController())", "Hit.bBlockingHit"):
            self.assertIn(control, optional)
        tick = car.split("void ALatebrakeCarPawn::Tick(", 1)[1].split("\nvoid ", 1)[0]
        self.assertIn("AngularVelocity.Z, TouchDrive.ThrottleActive() ? 1.0 : Throttle", tick)
        self.assertEqual(tick.count("ImpactDrive.AllowsPropulsion"), 3)
        launch = tick.split("LaunchFrame = LaunchAdmission.Advance({", 1)[1].split("});", 1)[0]
        self.assertIn("!bEffectiveBraking && DirectionPlan.AllowsPropulsion() &&", launch)
        self.assertIn("ImpactDrive.AllowsPropulsion", launch)
        self.assertIn("RightGripForce, bEffectiveBraking || DirectionPlan.Brake.OpposingThrottle", tick)
        self.assertIn("if (PitService.Observe(PitSample))", tick)
        self.assertNotIn("ImpactRecovery.Reset();", tick)

    def test_verified_turn_cannot_grant_rival_gate_or_override_traffic(self):
        rival = read("Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp")
        keys = (
            "Mode->ObserveRivalVerifiedGate();",
            "VerifiedTurnHandoff.OnVerifiedGate(Next, Route.GetNextWaypoint());",
            "TurnHandoff = VerifiedTurnHandoff.Observe(",
            "TurnHandoff.UsesAim() && !RouteCommand.Brake && !RouteCommand.Arrived",
            "Command.Throttle = std::min(Command.Throttle, TurnHandoff.ThrottleCeiling);",
            "YieldRivalToPlayer(HeadwayCommand, {",
        )
        positions = [rival.index(token) for token in keys]
        self.assertEqual(positions, sorted(positions))
        self.assertEqual(rival.count(keys[0]), 1)
        self.assertIn("bAllowOpponentTactics && bPlayerReady", rival[positions[2]:positions[3]])
        self.assertNotIn("ImpactRecovery", rival)
        cmake = read("Tests/Standalone/CMakeLists.txt")
        for feature, directory in (("SimulationImpactRecovery","Vehicles"),
                                   ("RivalVerifiedTurnHandoff","AI")):
            target = "add_latebrake_portable_research_test(" + feature + ")"
            self.assertEqual(cmake.count(target), 1)
            link = cmake.split(target, 1)[1].split(")", 1)[0]
            self.assertIn("../../Source/Latebrake/Private/" + directory + "/" + feature + ".cpp", link)


if __name__ == "__main__":
    unittest.main()
