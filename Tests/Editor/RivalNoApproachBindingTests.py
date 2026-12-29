"""Source-only proof that the actual rival uses audited waypoint stall recovery.

These checks do not compile or run Unreal Engine 5.8, Chaos or installed QA.
"""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


def load(relative):
    return (ROOT / relative).read_text(encoding="utf-8")


class RivalNoApproachBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.route = load("Source/Latebrake/Public/AI/RivalRouteProgress.h")
        cls.rival = load("Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp")
        cls.cmake = load("Tests/Standalone/CMakeLists.txt")
        cls.tests = load("Tests/Standalone/RivalNoApproachRecoveryTests.cpp")

    def test_real_rival_uses_measured_target_distance_and_chassis_speed(self):
        tick = self.rival.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        markers = (
            "Mode->IsRaceStartGreen()",
            "IsRacePhysicsReady()",
            "const FVector Position = GetActorLocation();",
            "const FVector Velocity = GetVelocity();",
            "const double FlatSpeed = FVector(Velocity.X, Velocity.Y, 0.f).Size();",
            "const latebrake::CircuitPoint Waypoint = latebrake::CircuitGate(Next);",
            "const double Distance = FVector::Dist2D(Position, Target);",
            "RivalGateTrace.Sample(",
            "Route.ObserveVerifiedGate(",
            "if (Observation.NeedsRecovery)",
            "const bool bRecovered = TryRecoverTo(",
            "Route.ReportRecoveryResult(bRecovered)",
        )
        self.assertEqual(
            [tick.index(marker) for marker in markers],
            sorted(tick.index(marker) for marker in markers),
        )
        self.assertIn(
            "Distance, FlatSpeed, static_cast<double>(DeltaSeconds)", tick
        )

    def test_no_approach_is_real_distance_not_free_speed_or_route_advancement(self):
        for required in (
            "MeaningfulApproachCm = 260.0",
            "NoApproachRecoverSeconds = 8.0",
            "NoApproachMinSpeedCmPerSecond = 450.0",
            "NoApproachMaxFrameSeconds = GateMaxObservationSeconds",
            "MaxQualifiedWaypointDistanceCm = 50000.0",
            "ApproachReferenceDistanceCm - MeaningfulApproachCm",
            "StationarySeconds >= 8.0 - 1.0e-9 || noApproachStall",
            "ResetApproachWindow();",
            "if (RecoveryPending || IsFinished()",
        ):
            self.assertIn(required, self.route)
        self.assertIn("bool ReportRecoveryResult(bool enginePlacementVerified)",
                      self.route)
        self.assertIn("++Recoveries;", self.route)
        self.assertIn("RecoveryPending = true;", self.route)
        self.assertLess(self.route.index("++Recoveries;"),
                        self.route.index("RecoveryPending = true;"))
        self.assertNotIn("SetActorLocation", self.route)
        self.assertNotIn("AwardCredits", self.route)
        self.assertNotIn("GetRace(", self.route)

    def test_player_and_rival_share_the_bounded_timing_predicate(self):
        gate = load("Source/Latebrake/Public/Racing/CircuitGateCrossing.h")
        self.assertIn("GateMaxObservationSeconds = 0.10;", gate)
        self.assertIn("std::isfinite(deltaSeconds) && deltaSeconds > 0.0", gate)
        self.assertIn("deltaSeconds <= GateMaxObservationSeconds", gate)
        self.assertIn("return HasQualifiedGateFrameTime(deltaSeconds);", self.route)
        tick = self.rival.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        self.assertLess(tick.index("HasQualifiedFrameTime("),
                        tick.index("RivalGateTrace.Sample("))
        session = load("Source/Latebrake/Public/Racing/CheckpointSessionTrace.h")
        timed = session.split("SampleTimedDetailed(", 1)[1]
        self.assertLess(timed.index("if (!HasQualifiedGateFrameTime(deltaSeconds))"),
                        timed.index("return SampleDetailed("))
        player = load("Source/Latebrake/Private/Racing/LatebrakeCheckpoint.cpp")
        player_tick = player.split("void ALatebrakeCheckpoint::Tick(", 1)[1]
        self.assertLess(player_tick.index("Mode->GetRace().IsFinished()"),
                        player_tick.index("MotionTrace.SampleTimedDetailed("))
        self.assertLess(player_tick.index("MotionTrace.SampleTimedDetailed("),
                        player_tick.index("Mode->RegisterCheckpoint("))

    def test_pause_menu_focus_interruptions_clear_stalled_time(self):
        tick = self.rival.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        before_physics = tick.split(
            "const FVector Position = GetActorLocation();", 1)[0]
        self.assertIn("Mode->IsFocusLossGuardActive()", before_physics)
        self.assertIn("Mode->IsManualRacePauseActive()", before_physics)
        self.assertIn("Mode->IsMenuOpen()", before_physics)
        self.assertIn("Route.SuspendObservation();", before_physics)
        self.assertLess(before_physics.index("Route.SuspendObservation();"),
                        before_physics.index("RivalGateTrace.Reset();"))
        self.assertIn("void SuspendObservation() noexcept", self.route)
        suspend = self.route.split(
            "void SuspendObservation() noexcept", 1
        )[1].split("RouteObservation Observe(", 1)[0]
        self.assertIn("StationarySeconds = 0.0;", suspend)
        self.assertIn("ResetApproachWindow();", suspend)
        for forbidden in ("NextWaypoint = ", "CompletedLaps = ",
                          "Recoveries = ", "RecoveryPending = "):
            self.assertNotIn(forbidden, suspend)

    def test_first_resumed_tick_checks_authoritative_session_revision(self):
        header = load("Source/Latebrake/Public/AI/LatebrakeRivalCar.h")
        mode = load("Source/Latebrake/Public/Game/LatebrakeRaceGameMode.h")
        actual_mode = load("Source/Latebrake/Private/Game/LatebrakeRaceGameMode.cpp")
        tick = self.rival.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        epoch = tick.split("const uint64 CurrentSessionRevision =", 1)[1].split(
            "const FVector Position = GetActorLocation();", 1
        )[0]
        self.assertIn("Mode->GetCheckpointSessionRevision()", epoch)
        self.assertIn("CurrentSessionRevision != LastQualifiedSessionRevision", epoch)
        self.assertIn("Route.SuspendObservation();", epoch)
        self.assertIn("RivalGateTrace.Reset();", epoch)
        self.assertIn("LastQualifiedSessionRevision = CurrentSessionRevision;", epoch)
        self.assertIn("bHasQualifiedSessionRevision = true;", epoch)
        self.assertIn("uint64 LastQualifiedSessionRevision = 0;", header)
        self.assertIn("bool bHasQualifiedSessionRevision = false;", header)
        self.assertIn("GetCheckpointSessionRevision() const", mode)
        for event in ("CheckpointSession.OnPauseTransition();",
                      "CheckpointSession.OnMenuReturnToRace();",
                      "CheckpointSession.OnRaceRestart();"):
            self.assertIn(event, actual_mode)
        for method in ("ResetPilot", "ConfigurePilot"):
            section = self.rival.split(
                "void ALatebrakeRivalCar::" + method + "(", 1
            )[1].split("void ALatebrakeRivalCar::", 1)[0]
            self.assertIn("bHasQualifiedSessionRevision = false;", section)

    def test_resets_and_invalid_samples_cannot_carry_teleport_authority(self):
        for marker in (
            "void Reset() noexcept", "ResetApproachWindow();",
            "if (deltaSeconds <= NoApproachMaxFrameSeconds)",
        ):
            if marker == "if (deltaSeconds <= NoApproachMaxFrameSeconds)":
                # Frame eligibility is combined with other physical gates.
                self.assertIn(
                    "deltaSeconds <= NoApproachMaxFrameSeconds",
                    self.route,
                )
            else:
                self.assertIn(marker, self.route)
        self.assertIn("if (Recoveries >= MaxRecoveries)", self.route)
        self.assertIn("if (!RecoveryPending)", self.route)
        self.assertIn("RecoveryPending = false;", self.route)

    def test_traffic_hold_defers_stall_without_masking_verified_gate(self):
        tick = self.rival.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        block = "const bool bStallEvidenceBlockedByTraffic ="
        self.assertLess(tick.index(block), tick.index("Route.ObserveVerifiedGate("))
        self.assertLess(tick.index(block), tick.index("FollowingBrakeHold.Apply("))
        self.assertIn("!bPlayerReady || FollowingBrakeHold.GetRemainingSeconds() > 0.0", tick)
        self.assertIn("bVerifiedGateCrossed, bStallEvidenceBlockedByTraffic,", tick)
        self.assertIn("bPermitRecoveryRequest);", tick)
        defer = "if (requiresPlaneCrossing && observationBlockedByTraffic)"
        self.assertLess(self.route.index("++NextWaypoint;"), self.route.index(defer))
        self.assertLess(self.route.index(defer), self.route.index("bool noApproachStall"))
        self.assertIn("SuspendObservation();", self.route.split(defer, 1)[1].split("}", 1)[0])

    def test_simulation_rejoin_ramp_is_after_authoritative_recovery_and_brakes(self):
        tick = self.rival.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        markers = (
            "Route.ReportRecoveryResult(bRecovered);",
            "RejoinPace.OnRecoveryResult(bReported && bRecovered &&",
            "SpinThrottleGuard.Apply(",
            "RejoinPace.Apply(",
            "SetAutonomousControls(static_cast<float>(SafeSpinCommand.Throttle)",
        )
        self.assertEqual([tick.index(m) for m in markers],
                         sorted(tick.index(m) for m in markers))
        self.assertIn("SpinLimitedCommand, static_cast<double>(DeltaSeconds),", tick)
        self.assertIn("GetHandlingMode() == ELatebrakeHandlingMode::SimulationInspired", tick)
        self.assertIn("RejoinPace.Suspend();", tick)
        self.assertIn("RejoinPace.Reset();", tick)
        policy = load("Source/Latebrake/Public/AI/RivalRejoinPace.h")
        for forbidden in ("TryRecoverTo", "SetAutonomousControls", "CompletedLaps",
                          "RegisterCheckpoint", "SetActorLocation"):
            self.assertNotIn(forbidden, policy)

    def test_sim_recovery_preflight_gates_attempt_budget_not_checkpoint_credit(self):
        tick = self.rival.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        markers = (
            "RivalGateTrace.Sample(",
            "Route.MayRequestRecoveryOnNextFrame(",
            "SelectSingleRivalRecovery(Next, {",
            "Route.ObserveVerifiedGate(",
            "if (Observation.NeedsRecovery)",
            "const bool bRecovered = TryRecoverTo(",
            "Route.ReportRecoveryResult(bRecovered)",
        )
        self.assertEqual([tick.index(m) for m in markers],
                         sorted(tick.index(m) for m in markers))
        guard = tick.split("if (bSimulationRecovery && bPlayerReady", 1)[1].split(
            "const bool bPermitRecoveryRequest", 1)[0]
        self.assertIn("!bVerifiedGateCrossed", guard)
        self.assertIn("const ALatebrakeCarPawn* Human = Player;", guard)
        self.assertIn("Human->GetVelocity()", guard)
        self.assertIn("Human->GetUniqueID()", guard)
        self.assertIn("!bSimulationRecovery || RecoveryLanding.Safe()", tick)
        self.assertIn("? RecoveryLanding.Pose : latebrake::RivalRecovery(RecoveryIndex)", tick)
        reject = self.route.index("if (!permitsRecoveryRequest)")
        self.assertLess(self.route.index("++NextWaypoint;"), reject)
        self.assertLess(reject, self.route.index("++Recoveries;"))
        self.assertLess(reject, self.route.index("RecoveryPending = true;"))
        self.assertIn("MayRequestRecoveryOnNextFrame", self.tests)
        self.assertIn("SingleRivalRecoveryStatus::AllCandidatesBlocked", self.tests)

    def test_stress_suite_is_in_strict_cxx_matrix(self):
        self.assertIn("RivalNoApproachRecoveryTests.cpp", self.cmake)
        self.assertIn("NAME RivalNoApproachRecovery", self.cmake)
        self.assertIn(
            "latebrake_rival_no_approach_recovery_tests PRIVATE /W4 /WX",
            self.cmake,
        )
        self.assertIn("200000", self.tests)
        self.assertIn("ReportRecoveryResult(", self.tests)
        self.assertIn("Meaningful", self.route)


if __name__ == "__main__":
    unittest.main()
