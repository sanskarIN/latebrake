"""Source composition only: no Chaos frames or native C++ are executed."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]

def read(path):
    return (ROOT / ("Source/Latebrake/" + path)).read_text(encoding="utf-8")

def ordered(test, source, *tokens):
    cursor = 0
    for token in tokens:
        i = source.find(token, cursor)
        test.assertNotEqual(i, -1, token)
        cursor = i + len(token)

class RivalSimulationTransitionCompositionTests(unittest.TestCase):
    def setUp(self):
        self.actor = read("Private/AI/LatebrakeRivalCar.cpp")
        self.pawn = read("Private/Vehicles/LatebrakeCarPawn.cpp")
        self.tick = self.actor.split("void ALatebrakeRivalCar::Tick(", 1)[1]

    def test_finished_arcade_selection_preempts_existing_coast_without_new_gate_credit(self):
        finish = self.actor.split("void ALatebrakeRivalCar::ApplyFinishClearance(", 1)[1].split("void ALatebrakeRivalCar::Tick(", 1)[0]
        ordered(self, self.tick, "if (Route.IsFinished())", "ApplyFinishClearance(", "Super::Tick(DeltaSeconds)", "return;", "RivalGateTrace.Sample(", "HandlingBridge.Observe({")
        switch = re.search(r"if \(bMeasuredPlayer && Player != this && Player->IsLocallyControlled\(\) &&\s+Player->GetHandlingMode\(\) == ELatebrakeHandlingMode::Arcade &&\s+GetHandlingMode\(\) == ELatebrakeHandlingMode::SimulationInspired\)\s*\{([^{}]+)\}", finish)
        self.assertIsNotNone(switch, "finished route must honor qualified explicit Arcade before old coast")
        ordered(self, switch[1], "ApplyDriverHandlingTransition(latebrake::RivalHandlingTransition::ReturnToArcade);", "FinishClearance.Reset();", "SetAutonomousControls(0.f, 0.f, true);", "return;")
        self.assertLess(switch.end(), finish.index("FinishClearance.Observe({"))
        ordered(self, finish, "IsValid(Player) && Player->IsRacePhysicsReady()", switch[0], "Player->GetTeleportRevision()", "if (!Rollout.Brake)", "ClearAutonomousAxisSmoothing();", "SetAutonomousControls(0.f, 0.f, Rollout.Brake);")
        for forbidden in ("Route.Reset(", "ObserveRivalVerifiedGate(", "BeginAtVerifiedFinish(", "TryRecoverTo("):
            self.assertNotIn(forbidden, finish)
        transition = self.actor.split("void ALatebrakeRivalCar::ApplyDriverHandlingTransition(", 1)[1].split("void ALatebrakeRivalCar::ResetPilot(", 1)[0]
        ordered(self, transition, "ReturnToArcade", "SelectArcade();", "ResetOpponentTrafficMemory();", "ClearAutonomousAxisSmoothing();")
        arcade = self.pawn.split("void ALatebrakeCarPawn::SelectArcade()", 1)[1].split("void ALatebrakeCarPawn::SelectSimulation()", 1)[0]
        self.assertNotIn("TeleportRevision", arcade)
        self.assertNotIn("ResetPilot", arcade)

    def test_mode_or_opponent_handback_preserves_true_gate_before_tactical_pacing(self):
        ordered(self, self.tick, "RivalGateTrace.Sample(", "HandlingBridge.Observe({",
                "ApplyDriverHandlingTransition(", "OpponentEpoch.Observe({", "ResetOpponentTrafficMemory();",
                "bNewHandlingMode || !bPlayerReady", "!bVerifiedGateCrossed &&", "Route.ObserveVerifiedGate(",
                "bVerifiedGateCrossed, bStallEvidenceBlockedByTraffic", "if (Observation.Advanced)",
                "Mode->ObserveRivalVerifiedGate();", "VerifiedTurnHandoff.OnVerifiedGate(",
                "if (Observation.NeedsRecovery)", "Route.ReportRecoveryResult(bRecovered)",
                "if (Observation.Completed)", "if (!bNewHandlingMode &&", "FinishClearance.BeginAtVerifiedFinish(",
                "if (bNewHandlingMode)", "SetAutonomousControls(0.f, 0.f, true);", "return;",
                "YieldRivalToPlayer(HeadwayCommand,", "ResolveRivalPassTraffic(",
                "ObstructionHistory.Observe({", "ObstructionHistory.ApplyHandback(",
                "JunctionConflictPace.Apply(", "Observation.Advanced")
        route = read("Public/AI/RivalRouteProgress.h")
        ordered(self, route, "if (RecoveryPending", "forwardPlaneCrossed", "if (requiresPlaneCrossing && observationBlockedByTraffic)")
        self.assertEqual(self.tick.count("Mode->ObserveRivalVerifiedGate();"), 1)

    def test_reset_and_placement_keep_impact_and_launch_receipts_distinct(self):
        mode = read("Private/Game/LatebrakeRaceGameMode.cpp")
        ordered(self, mode, "Car->ResetDrivingStats();", "Car->TryRecoverTo(GetStartPosition()", "RestartPlacement.OnRestartPlacementResult(")
        header = read("Public/Vehicles/LatebrakeCarPawn.h")
        reset = header.split("void ResetDrivingStats()", 1)[1].split("\n", 1)[0]
        ordered(self, reset, "LaunchAdmission.Reset();", "ImpactRecovery.Reset();", "SimulationPit.Reset();")
        ordered(self, self.pawn, "ImpactRecovery.Advance({", "GroundSample, GetTeleportRevision()", "LaunchAdmission.Advance({", "GroundSample, GetTeleportRevision()", "DirectionPlan.AllowsPropulsion() && ImpactDrive.AllowsPropulsion &&", "LaunchFrame.AllowsPropulsion", "Chassis->AddForce(BaseMotorForce)", "LaunchAdmission.RecordMotorSubmission(")
        impact = read("Private/Vehicles/SimulationImpactRecovery.cpp")
        suspend = impact.split("void SimulationImpactRecovery::Suspend()",1)[1].split("void SimulationImpactRecovery::Reset()",1)[0]
        self.assertNotIn("Pending = false", suspend)
        self.assertIn("LastEpoch = 0", suspend)

if __name__ == "__main__":
    unittest.main()
