"""Check the Unreal call order; these checks do not run a race or compile C++."""
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[2]


class RivalHandlingBridgeBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        def load(path):
            return (ROOT / path).read_text(encoding="utf-8")
        cls.actor = load("Source/Latebrake/Private/AI/LatebrakeRivalCar.cpp")
        cls.pawn = load("Source/Latebrake/Public/Vehicles/LatebrakeCarPawn.h")
        cls.test_build = load("Tests/Standalone/CMakeLists.txt")

    def test_live_mode_comes_only_from_qualified_human(self):
        tick = self.actor.split("void ALatebrakeRivalCar::Tick(", 1)[1]
        order = (
            "Mode->IsRaceStartGreen()", "Mode->HasLocalPlayerDriver()",
            "HasQualifiedFrameTime(", "Mode->GetCheckpointSessionRevision()",
            "RivalGateTrace.Sample(", "UGameplayStatics::GetPlayerPawn(this, 0)",
            "bPlayerReady && Player != this", "Player->IsLocallyControlled()",
            "Player->GetUniqueID()", "Player->GetTeleportRevision()",
            "HandlingBridge.Observe({", "bQualifiedLocalDriver ? ObservedPlayerActor : 0",
            "bQualifiedLocalDriver ? ObservedPlayerPlacement : 0", "Player->GetHandlingMode()",
            "ApplyDriverHandlingTransition(", "bNewHandlingMode || !bPlayerReady",
            "Route.ObserveVerifiedGate(",
        )
        points = [tick.index(token) for token in order]
        self.assertEqual(points, sorted(points))
        self.assertEqual(tick.count("HandlingBridge.Observe({"), 1)
        self.assertIn("HandlingMode = ELatebrakeHandlingMode::Arcade;", self.pawn)

    def test_switch_resets_only_tactical_state_preserving_gate_authority(self):
        body = self.actor.split("void ALatebrakeRivalCar::ApplyDriverHandlingTransition(", 1)[1]
        body = body.split("void ALatebrakeRivalCar::ResetPilot(", 1)[0]
        for marker in (
            "EnterSimulation", "SelectSimulation();", "ReturnToArcade", "SelectArcade();",
            "ResetOpponentTrafficMemory();", "OpponentEpoch.Reset();",
            "RoutePacePreview.Reset();", "RejoinPace.Suspend();",
            "ClearAutonomousAxisSmoothing();",
        ):
            self.assertIn(marker, body)
        for forbidden in (
            "Route.Reset(", "Route.Configure(", "RivalGateTrace.Reset(",
            "TryRecoverTo(", "ObserveRivalVerifiedGate(", "SetActorLocation",
        ):
            self.assertNotIn(forbidden, body)

    def test_transition_cannot_blindly_reuse_previous_mode_control(self):
        self.assertIn("if (!bNewHandlingMode &&", self.actor)
        sequence = self.actor.split("// The same physical sample could still award", 1)[1]
        sequence = sequence.split("RivalGateRunThroughPoint", 1)[0]
        points = [sequence.index(x) for x in (
            "if (bNewHandlingMode)", "SetAutonomousControls(0.f, 0.f, true)",
            "Super::Tick(DeltaSeconds)", "return;",
        )]
        self.assertEqual(points, sorted(points))

    def test_interruption_discards_incomplete_confirmation(self):
        for before in self.actor.split("Route.SuspendObservation();")[1:]:
            self.assertIn("HandlingBridge.Reset();", before[:95])
        self.assertEqual(self.actor.count("HandlingObservationSequence = 0;"), 2)

    def test_fixture_links_real_production_provider(self):
        self.assertIn("add_latebrake_portable_research_test(RivalHandlingBridge)",
                      self.test_build)
        self.assertIn("../../Source/Latebrake/Private/AI/RivalHandlingBridge.cpp",
                      self.test_build)
