"""Source integration, not native Unreal render/input qualification."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]

class MainDestinationGridBindingTests(unittest.TestCase):
    def test_navigation_only_on_main(self):
        mode = (ROOT / "Source/Latebrake/Private/Game/LatebrakeRaceGameMode.cpp").read_text()
        activation = mode.split("void ALatebrakeRaceGameMode::MenuActivate()", 1)[1]
        first = activation.split("else if (Page == latebrake::MenuPage::QuickRace)", 1)[0]
        self.assertIn("Menu.Open(Menu.MainDestination());", first)
        for forbidden in ("RestartRace(", "SaveRecords(", "StartCareerEvent(", "CloseMenuForRace("):
            self.assertNotIn(forbidden, first)
        browse = mode.split("void ALatebrakeRaceGameMode::CycleCareerEvent()", 1)[1]
        self.assertLess(browse.index("if (Menu.BrowseMainDestination()) return;"),
                        browse.index("const int32 Original = CareerMenuSelection"))
    def test_graphic_and_text_fallback_share_destination(self):
        hud = (ROOT / "Source/Latebrake/Private/UI/LatebrakeRaceHUD.cpp").read_text()
        self.assertIn("Mode->GetMainMenuDestination()", hud)
        self.assertIn("MenuPresentation.Primary = MainCard->Open;", hud)
        section = hud.split("case latebrake::MenuPage::Main:", 1)[1].split("case latebrake::MenuPage::QuickRace:", 1)[0]
        for marker in ("CalculateMainDestinationGrid(", "SafeTextWidth", "MenuPlan.OverflowNoticeY",
                       "MenuDetails.Num() == 0", "MeasureMainDestinationGrid(", "TextPlan.Valid",
                       "Card.Page == MainDestination", "DrawnMenuRows += Grid.ReservedRows",
                       "SELECTED: %s", "if (!bGridDrawn)"):
            self.assertIn(marker, section)
        self.assertNotIn("Mode->MenuActivate(", section)
    def test_registered_portable_regression(self):
        cmake = (ROOT / "Tests/Standalone/CMakeLists.txt").read_text()
        for marker in ("HudMainDestinationGridTests.cpp", "NAME HudMainDestinationGrid", "/W4 /WX", "-Wpedantic -Werror"):
            self.assertIn(marker, cmake)

if __name__ == "__main__":
    unittest.main()
