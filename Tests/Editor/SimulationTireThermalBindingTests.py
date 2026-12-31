"""Source-stage ties between measured tire work and the original player force envelope."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


def read(name):
    return (ROOT / name).read_text(encoding="utf-8")


class SimulationTireThermalBindingTests(unittest.TestCase):
    def test_same_measured_frame_drives_optional_heat_and_upstream_fade(self):
        pawn = read("Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp")
        tick = pawn.split("void ALatebrakeCarPawn::Tick(", 1)[1].split(
            "void ALatebrakeCarPawn::ApplySignalLights(", 1)[0]
        order = ("GetPhysicsAngularVelocityInRadians()", "SimulationSurface.Advance(",
                 "TireThermal.Advance(", "CalculateGripLimitedBraking(",
                 "CalculateLateralGripForce(", "CalculateTractionLimitedPropulsion(")
        self.assertEqual([tick.index(x) for x in order], sorted(tick.index(x) for x in order))
        self.assertEqual(tick.count("GetPhysicsAngularVelocityInRadians()"), 1)
        self.assertIn("GetTeleportRevision(), SimulationTires, static_cast<double>(ProbeForwardCm)", tick)
        self.assertIn("TireGripForces = TireCondition.GripMultiplier();", tick)
        self.assertIn("TireGripForces = ThermalTires.Valid ? ThermalTires.GripMultiplier", tick)
        self.assertIn("TireThermal.ConservativeRetainedGrip()", tick)
        self.assertIn("ThermalTires.RearGripRelativeCeiling", tick)
        self.assertIn("ThermalTires.Front.GripMultiplier, ThermalTires.Rear.GripMultiplier", tick)
        self.assertIn("if (bUseSimulationSurface)", tick)

    def test_race_and_real_pit_reset_heat_other_interruptions_suspend(self):
        pawn = read("Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp")
        header = read("Source/Latebrake/Public/Vehicles/LatebrakeCarPawn.h")
        clear = pawn.split("void ALatebrakeCarPawn::ClearDriverInputs()", 1)[1].split("\nvoid ", 1)[0]
        self.assertIn("TireThermal.Suspend();", clear)
        self.assertNotIn("TireThermal.Reset();", clear)
        pit = pawn.split("if (PitService.Observe(PitSample))", 1)[1].split("NitroBoost.RefillAtPit();", 1)[0]
        self.assertIn("TireCondition.ReplaceAtPit();", pit)
        self.assertIn("TireThermal.Reset();", pit)
        race = header.split("void ResetDrivingStats()", 1)[1].split(" }", 1)[0]
        self.assertIn("TireThermal.Reset();", race)

    def test_portable_runtime_test_uses_thermal_and_surface_providers(self):
        therm = read("Source/Latebrake/Private/Vehicles/SimulationTireThermal.cpp")
        cmake = read("Tests/Standalone/CMakeLists.txt")
        self.assertIn("AdvanceThermalNetwork(", therm)
        for authority in ("AddForce(", "SetPhysicsLinearVelocity(", "GetWorld(", "SpawnActor("):
            self.assertNotIn(authority, therm)
        self.assertIn("add_latebrake_portable_research_test(SimulationTireThermal)", cmake)
        self.assertIn("../../Source/Latebrake/Private/Vehicles/SimulationTireThermal.cpp", cmake)
        self.assertIn("../../Source/Latebrake/Private/Vehicles/SimulationSurfaceResponse.cpp", cmake)


if __name__ == "__main__":
    unittest.main()
