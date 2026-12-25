"""Bind the AI cap to the exact same pawn physics tick (not a device test)."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class RivalLandingHandbackBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        def read(path):
            return (ROOT / path).read_text(encoding="utf-8")
        cls.rival = read("Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp")
        cls.provider = read("Source/Latebrake/Private/AI/RivalLandingHandback.cpp")
        cls.header = read("Source/Latebrake/Public/Vehicles/LatebrakeCarPawn.h")
        cls.pawn = read("Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp")
        cls.smoother = read("Source/Latebrake/Public/Vehicles/DriverInputSafety.h")
        cls.cmake = read("Tests/Standalone/CMakeLists.txt")

    def test_both_raw_and_filter_are_lowered_before_base_updates_support(self):
        final = self.rival.split("const latebrake::PilotCommand PostRejoinCommand", 1)[1]
        order = (
            "RejoinPace.Apply(", "LandingHandback.Apply(PostRejoinCommand, {",
            "static_cast<uint64>(GFrameCounter), GetTeleportRevision()",
            "Position.Z, Velocity.Z", "ReentrySupport.QualifiedProbes",
            "ReentrySupport.DriveTractionPercent",
            "CapAutonomousForwardThrottleHistory(",
            "static_cast<float>(Landing.PositiveThrottleMemoryCeiling)", "SafeSpinCommand = SectorPace.Command",
            "SetAutonomousControls(", "Super::Tick(DeltaSeconds);",
        )
        positions = [final.index(a) for a in order]
        self.assertEqual(positions, sorted(positions))
        base = self.pawn.split("void ALatebrakeCarPawn::Tick(", 1)[1]
        positions = [base.index(a) for a in (
            "SmoothThrottle(", "RawThrottle = SmoothedThrottle;",
            "EvaluateChassisGroundContact(", "LastGroundContact = GroundContact;",
            "GroundContact.HasDriveContact",
        )]
        self.assertEqual(positions, sorted(positions))
        self.assertIn("prior + std::clamp(target - prior, -step, step)", self.smoother)
        dt, previous, target = 0.05, 0.81, 0.0
        legacy = previous + max(-4 * dt, min(4 * dt, target - previous))
        capped = min(previous, 0.0) + max(-4 * dt, min(4 * dt, target))
        self.assertGreater(legacy, 0.5)
        self.assertEqual(capped, 0.0)

    def test_only_positive_filtered_throttle_is_changed(self):
        guard = self.header.split("void CapAutonomousForwardThrottleHistory(", 1)[1]
        guard = guard.split("UPROPERTY(", 1)[0]
        self.assertIn("Ceiling >= 0.f && Ceiling < 1.f && SmoothedThrottle > Ceiling", guard)
        self.assertIn("SmoothedThrottle = Ceiling;", guard)
        for marker in ("SmoothedSteering", "bBraking", "TouchDrive", "ResetDrivingStats"):
            self.assertNotIn(marker, guard)
        for marker in ("ObserveVerifiedGate", "SetActorLocation", "TryRecoverTo",
                       ".Steering =", ".Brake =", "SetAutonomousControls"):
            self.assertNotIn(marker, self.provider)
        self.assertIn("!command.Brake && !command.Arrived", self.provider)
        self.assertIn("return Output(command, Phase::Legacy);", self.provider)

    def test_existing_score_recovery_and_grip_remain_upstream(self):
        actor = self.rival.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        sequence = ("Route.ObserveVerifiedGate(", "Mode->ObserveRivalVerifiedGate();",
                    "Route.ReportRecoveryResult(", "YieldRivalToPlayer(",
                    "SpinThrottleGuard.Apply(", "RejoinPace.Apply(", "LandingHandback.Apply(")
        positions = [actor.index(x) for x in sequence]
        self.assertEqual(positions, sorted(positions))
        self.assertEqual(actor.count("Mode->ObserveRivalVerifiedGate();"), 1)
        self.assertIn("RivalLandingHandback.cpp", self.cmake)
