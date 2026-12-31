"""Check the local live motor hook and both provider-linked targets, not native execution."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]

def read(path):
    return (ROOT / path).read_text(encoding="utf-8")

def ordered(case, source, *tokens):
    previous = 0
    for token in tokens:
        current = source.find(token, previous)
        case.assertNotEqual(current, -1, token)
        previous = current + len(token)

class SimulationPowerReapplicationBindingTests(unittest.TestCase):
    def test_local_measured_motor_budget_never_preempts_braking_or_second_dispatch(self):
        pawn = read("Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp")
        live = pawn.split("bool bObservedRollingPower = false;", 1)[1]
        ordered(self, live, "if (GroundContact.HasDriveContact &&", "!bEffectiveBraking &&",
                "DirectionPlan.AllowsPropulsion() && ImpactDrive.AllowsPropulsion",
                "LaunchFrame.AllowsPropulsion", "auto Cap = latebrake::CalculateTractionLimitedPropulsion({",
                "if (!Cap.Valid)", "if (bUseSimulationDrive)", "PowerReapplication.Advance({",
                "GroundSample, GetTeleportRevision(), LongitudinalSpeed, Mass",
                "TransmissionFrame.Gear, TransmissionFrame.Shifting, totalRequest, Cap",
                "Cap = Recovery.Cap;", "Cap.ForwardForce = 0.0;", "Cap.ForceScale = 0.0;",
                "GearPowerFactor *= static_cast<float>(Cap.ForceScale)",
                "Chassis->AddForce(BaseMotorForce)", "LaunchAdmission.RecordMotorSubmission(",
                "if (!bObservedRollingPower)", "PowerReapplication.Suspend();",
                "SpeedLimitPlan.Phase == latebrake::SimulationSpeedPhase::SoftLimiting")
        self.assertEqual(pawn.count("Chassis->AddForce(BaseMotorForce)"), 1)
        selector = pawn.split("void ALatebrakeCarPawn::SelectArcade()",1)[1].split("void ALatebrakeCarPawn::SetupPlayerInputComponent(",1)[0]
        self.assertEqual(selector.count("PowerReapplication.Suspend();"), 2)

    def test_portable_registrations_use_real_provider_dependencies(self):
        cmake = read("Tests/Standalone/CMakeLists.txt")
        for name, sources in {
            "SimulationPowerReapplication": ("Vehicles/SimulationPowerReapplication.cpp", "Vehicles/SimulationDriveDelivery.cpp"),
            "RivalGridLaunchExposure": ("AI/RivalGridLaunchExposure.cpp",),
        }.items():
            self.assertEqual(cmake.count("add_latebrake_portable_research_test(" + name + ")"), 1)
            body = cmake.split("target_sources(latebrake_research_" + name + " PRIVATE", 1)[1].split(")", 1)[0]
            self.assertEqual(body.split(), ["../../Source/Latebrake/Private/" + p for p in sources])
            self.assertTrue((ROOT / "Tests/Standalone" / (name + "Tests.cpp")).is_file())
