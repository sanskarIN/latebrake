"""Native source wiring; not evidence of Unreal compilation or OS input delivery."""
from pathlib import Path
import unittest
ROOT=Path(__file__).resolve().parents[2]
def read(path): return (ROOT/path).read_text()
class MainPointerBindingTests(unittest.TestCase):
    def test_pointer_uses_last_rendered_receipt(self):
        hud=read("Source/Latebrake/Private/UI/LatebrakeRaceHUD.cpp")
        for marker in ("HitPresentedMainDestination(MainGridPresentation,", "Mode->GetMenuPresentationRevision()",
                       "MainGridPawn.Get() == PlayerOwner->GetPawn()", "MainGridPresentation = {};",
                       "RecordMainDestinationPresentation(Grid,", "MainGridPawn = PlayerOwner->GetPawn();"):
            self.assertIn(marker,hud)
        self.assertLess(hud.index("MainGridPresentation = {};"),hud.index("RecordMainDestinationPresentation(Grid,"))
    def test_consumed_main_hit_cannot_reach_existing_activation(self):
        pawn=read("Source/Latebrake/Private/Vehicles/LatebrakeCarPawn.cpp")
        section=pawn.split("const auto MainHit = Hud->HitTestMainMenuCard",1)[1].split("const latebrake::DesktopMenuMouseAction Action",1)[0]
        for marker in ("MainHit.Consumed", "ClearDriverInputs();", "Mode->TryOpenMainMenuCard(MainHit.Destination, MainHit.Revision);", "return;"):
            self.assertIn(marker,section)
        self.assertNotIn("Mode->MenuActivate()",section)
    def test_game_mode_revalidates_revision_and_focus_loss(self):
        mode=read("Source/Latebrake/Private/Game/LatebrakeRaceGameMode.cpp")
        section=mode.split("bool ALatebrakeRaceGameMode::TryOpenMainMenuCard",1)[1].split("void ALatebrakeRaceGameMode::MenuActivate()",1)[0]
        for marker in ("HasLocalPlayerDriver()", "IsFocusLossGuardActive()", "Menu.OpenPresentedMainDestination(Destination, ExpectedRevision)", "GaragePurchaseConfirm.Reset();"):
            self.assertIn(marker,section)
        for forbidden in ("RestartRace(", "SaveRecords(", "StartCareerEvent(", "CloseMenuForRace("):
            self.assertNotIn(forbidden,section)
        focus=mode.split("void ALatebrakeRaceGameMode::PauseForAppInterruption()",1)[1]
        self.assertIn("Menu.InvalidatePresentation();",focus)
    def test_registered_portable_tests(self):
        cmake=read("Tests/Standalone/CMakeLists.txt")
        for marker in ("HudMainDestinationPointerTests.cpp", "NAME HudMainDestinationPointer", "/W4 /WX", "-Wpedantic -Werror"):
            self.assertIn(marker,cmake)
if __name__=="__main__": unittest.main()
