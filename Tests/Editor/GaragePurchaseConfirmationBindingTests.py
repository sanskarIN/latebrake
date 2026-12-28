"""Source contract for two-step garage spending in the Unreal game mode.

This does not run UnrealHeaderTool, cook maps or prove saved-game behavior
on installed hardware. The portable C++ tests exercise the actual gate.
"""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


def source(name):
    return (ROOT / name).read_text(encoding="utf-8")


class GaragePurchaseConfirmationBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mode = source("Source/Latebrake/Private/Game/LatebrakeRaceGameMode.cpp")
        cls.header = source("Source/Latebrake/Public/Game/LatebrakeRaceGameMode.h")
        cls.policy = source("Source/Latebrake/Public/Garage/GaragePurchaseConfirmation.h")
        cls.tests = source("Tests/Standalone/GaragePurchaseConfirmationTests.cpp")
        cls.cmake = source("Tests/Standalone/CMakeLists.txt")
        cls.hud = source("Source/Latebrake/Private/UI/LatebrakeRaceHUD.cpp")

    def test_all_three_spend_calls_require_approval_before_mutating(self):
        methods = (
            ("GarageUnlockNext", "GarageUpgradeEngine", "Garage.Unlock(",
             "GaragePurchaseKind::UnlockVehicle"),
            ("GarageUpgradeEngine", "GarageUpgradeGrip",
             "Garage.Upgrade(latebrake::UpgradeKind::Engine)",
             "GaragePurchaseKind::UpgradeEngine"),
            ("GarageUpgradeGrip", "RefreshRival",
             "Garage.Upgrade(latebrake::UpgradeKind::Grip)",
             "GaragePurchaseKind::UpgradeGrip"),
        )
        for start, end, mutation, kind in methods:
            with self.subTest(start=start):
                body = self.mode.split(
                    f"void ALatebrakeRaceGameMode::{start}()", 1)[1].split(
                    f"void ALatebrakeRaceGameMode::{end}()", 1)[0]
                for marker in ("CanEditGarageDuringRace(",
                               "!Menu.IsOpen() || Menu.Current() != latebrake::MenuPage::Garage",
                               "GaragePurchaseConfirm.ConfirmOrStage(",
                               "Garage.Snapshot()", "FPlatformTime::Seconds()",
                               "ProfileWriteCheckpoint SavedProfile(",
                               "SaveRecords()", "SavedProfile.Rollback()"):
                    self.assertIn(marker, body)
                self.assertIn(kind, body)
                self.assertLess(
                    body.index("GaragePurchaseConfirm.ConfirmOrStage("),
                    body.index(mutation))
                self.assertLess(
                    body.index("GaragePurchaseConfirm.ConfirmOrStage("),
                    body.index("ProfileWriteCheckpoint SavedProfile("))

    def test_session_page_and_selection_transitions_cancel_pending(self):
        self.assertIn('#include "Garage/GaragePurchaseConfirmation.h"',
                      self.header)
        self.assertIn("GaragePurchaseConfirmation GaragePurchaseConfirm;",
                      self.header)
        for method in ("RestartRace", "CloseMenuForRace", "ToggleMenu",
                       "MenuNext", "MenuPrevious", "MenuActivate",
                       "GarageNextVehicle"):
            section = self.mode.split(
                f"void ALatebrakeRaceGameMode::{method}()", 1)[1]
            self.assertIn("GaragePurchaseConfirm.Reset();",
                          section[:300], method)
        self.assertIn("Q/U/I press twice", self.hud)
        self.assertNotIn("GaragePurchaseConfirm", source(
            "Source/Latebrake/Public/Progression/LatebrakePlayerSave.h"))

    def test_keyboard_and_controller_back_dismiss_only_a_live_garage_offer(self):
        bindings = source("Config/DefaultInput.ini")
        for key in ("Escape", "Gamepad_Special_Right"):
            self.assertIn(f'ActionName="Pause",Key={key})', bindings)
        pawn = source("Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp")
        self.assertIn('TEXT("Pause"), IE_Pressed, this, &ALatebrakeCarPawn::TogglePause', pawn)
        toggle_pause = pawn.split("void ALatebrakeCarPawn::TogglePause()", 1)[1]
        self.assertIn("Mode->ToggleRacePause();", toggle_pause.split("\nvoid ", 1)[0])

        pause = self.mode.split(
            "void ALatebrakeRaceGameMode::ToggleRacePause()", 1)[1]
        pause = pause.split("\nvoid ALatebrakeRaceGameMode::", 1)[0]
        gate, normal_close = pause.split("ToggleMenu();", 1)
        conditions, cancel = gate.split("GaragePurchaseConfirm.Reset();", 1)
        for marker in (
            "if (Menu.IsOpen())",
            "Menu.Current() == latebrake::MenuPage::Garage",
            "CanEditGarageDuringRace(bCareerRace, Race)",
            "GaragePurchaseConfirm.Preview(Garage.Snapshot(), FPlatformTime::Seconds()).IsPending()",
        ):
            self.assertIn(marker, conditions)
        self.assertNotIn("GaragePurchaseConfirm.HasPending()", gate)
        self.assertIn("Purchase offer canceled.", cancel)
        self.assertIn("return;", cancel)
        self.assertIn("return;", normal_close)
        for forbidden in ("SetGamePaused(", "OnExplicitResume(", "SyncDesktopMenuPointerMode(",
                          "Menu.Close(", "Garage.Unlock(", "Garage.Upgrade(",
                          "ConfirmOrStage(", "SaveRecords("):
            self.assertNotIn(forbidden, gate)

    def test_focus_loss_cancels_before_race_guard_can_ignore_menu(self):
        body = self.mode.split(
            "void ALatebrakeRaceGameMode::PauseForAppInterruption()", 1
        )[1].split("\nvoid ALatebrakeRaceGameMode::", 1)[0]
        cancellation = body.split("AppFocusGuard.OnFocusLost(", 1)[0]
        self.assertIn("if (GaragePurchaseConfirm.HasPending())", cancellation)
        self.assertIn("GaragePurchaseConfirm.Reset();", cancellation)
        self.assertIn("Focus lost: offer canceled.", cancellation)
        self.assertLess(body.index("GaragePurchaseConfirm.Reset();"),
                        body.index("FocusLossTransition::Ignored"))
        for forbidden in ("Garage.Unlock(", "Garage.Upgrade(",
                          "Garage.Select(", "SaveRecords()", "ConfirmOrStage("):
            self.assertNotIn(forbidden, cancellation)

    def test_live_countdown_is_read_only_and_always_context_gated(self):
        self.assertIn(
            "FString GetGaragePurchaseDisplayFeedback() const;",
            self.header,
        )
        self.assertIn("GaragePendingPurchaseView", self.policy)
        self.assertIn("GarageSnapshot current, double nowSeconds) const noexcept",
                      self.policy)
        self.assertIn("SameSnapshot(current, Saved)", self.policy)
        self.assertIn("elapsed > ConfirmWindowSeconds", self.policy)
        self.assertIn("elapsed < 0.0", self.policy)
        self.assertIn("ConfirmWindowSeconds - elapsed", self.policy)
        status = self.mode.split(
            "FString ALatebrakeRaceGameMode::GetGaragePurchaseDisplayFeedback() const",
            1,
        )[1].split(
            "int32 ALatebrakeRaceGameMode::GetNextLockedVehicleCost() const",
            1,
        )[0]
        for essential in (
            "!Menu.IsOpen()", "Menu.Current() != latebrake::MenuPage::Garage",
            "GaragePurchaseConfirm.HasPending()",
            "CanEditGarageDuringRace(",
            "GaragePurchaseConfirm.Preview(Garage.Snapshot(), FPlatformTime::Seconds())",
            "Preview.IsPending()", "Preview.SecondsRemaining",
            "Offer expired or garage changed", "PRESS %s AGAIN (%.1fs)",
            "GaragePurchaseKind::UnlockVehicle",
            "GaragePurchaseKind::UpgradeEngine",
            "GaragePurchaseKind::UpgradeGrip",
        ):
            self.assertIn(essential, status)
        for forbidden in (
            "Garage.Unlock(", "Garage.Upgrade(", "Garage.Select(",
            "GaragePurchaseConfirm.ConfirmOrStage(", "SaveRecords()",
            "ApplyGarageToPlayer()", "Garage.EarnCredits(",
        ):
            self.assertNotIn(forbidden, status)
        self.assertIn(
            "DrawPinned(Mode->GetGaragePurchaseDisplayFeedback(), true)",
            self.hud,
        )
        page = self.hud.split(
            "case latebrake::MenuPage::Garage:", 1
        )[1].split("case latebrake::MenuPage::Results:", 1)[0]
        self.assertIn(
            "MenuLine(Mode->GetGaragePurchaseDisplayFeedback(), true)", page
        )
        # The HUD's measured text fitting clips from the right. The key
        # and deadline must be ahead of the action/cost so they stay visible.
        self.assertIn(
            'TEXT("PRESS %s AGAIN (%.1fs) | %s %d CR")', status
        )
        self.assertLess(
            status.index('Key, Preview.SecondsRemaining'),
            status.index('Action, Preview.Price') if 'Action, Preview.Price' in status
            else len(status),
        )
        self.assertIn("gate.Preview(before, 18.0)", self.tests)
        self.assertIn("gate.Preview(before, 18.0001)", self.tests)
        self.assertIn("gate.Preview(changedBefore, 11.0)", self.tests)

    def test_policy_checks_snapshot_price_kind_and_monotonic_deadline(self):
        for marker in ("ConfirmWindowSeconds = 8.0", "SameSnapshot(",
                       "kind == Kind", "subject == Subject",
                       "price == Price", "elapsed >= 0.0",
                       "elapsed <= ConfirmWindowSeconds",
                       "std::isfinite(nowSeconds)", "Reset();",
                       "return true;"):
            self.assertIn(marker, self.policy)
        self.assertIn("10000", self.tests)
        self.assertIn("quiet_NaN", self.tests)
        self.assertIn("GaragePurchaseConfirmationTests.cpp", self.cmake)
        self.assertIn("NAME GaragePurchaseConfirmation", self.cmake)
        self.assertIn("/W4 /WX", self.cmake)


if __name__ == "__main__":
    unittest.main()
