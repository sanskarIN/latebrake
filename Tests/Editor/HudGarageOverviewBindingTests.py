"""Source bindings only, not native vehicle rendering or device qualification."""
from pathlib import Path
import unittest
ROOT = Path(__file__).resolve().parents[2]
class GarageOverviewBindingTests(unittest.TestCase):
    def test_observation_only_cards_and_existing_details(self):
        hud = (ROOT / "Source/Latebrake/Private/UI/LatebrakeRaceHUD.cpp").read_text()
        section = hud.split("case latebrake::MenuPage::Garage:", 1)[1].split("case latebrake::MenuPage::Results:", 1)[0]
        for marker in ("BuildGarageCatalogView(Mode->GetGarageSnapshot())", "ReadGarageOverview(Mode->GetGarageSnapshot())",
                       "CalculateGarageOverviewLayout(", "SafeTextWidth", "MenuPlan.OverflowNoticeY", "MenuDetails.Num() == 0",
                       "MeasureGarageOverview(", "TextPlan.Valid && bAllSchematicsValid", "DrawnMenuRows += GarageGrid.ReservedRows",
                       "Catalog.SelectedVehicle + 1", "GARAGE CAR %d/%d", "EARLIER CARS FIRST", "Q PREVIEW"):
            self.assertIn(marker, section)
        for forbidden in ("Garage.Unlock(", "Garage.Upgrade(", "Mode->GarageSelectVehicle(", "SaveRecords("):
            self.assertNotIn(forbidden, section)
    def test_strict_registered_portable_regression(self):
        cmake = (ROOT / "Tests/Standalone/CMakeLists.txt").read_text()
        for marker in ("HudGarageOverviewTests.cpp", "NAME HudGarageOverview", "/W4 /WX", "-Wpedantic -Werror"):
            self.assertIn(marker, cmake)
if __name__ == "__main__":
    unittest.main()
