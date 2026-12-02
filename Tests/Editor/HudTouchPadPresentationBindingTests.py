"""Source wiring check; not Android device or Unreal rendering evidence."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]

class HudTouchPadPresentationBindingTests(unittest.TestCase):
    def test_read_only_rendering_preserves_touch_authority(self):
        hud = (ROOT / "Source/Latebrake/Private/UI/LatebrakeRaceHUD.cpp").read_text(encoding="utf-8")
        section = hud.split("const auto DrawPad = [&]", 1)[1].split("#else", 1)[0]
        for marker in (
            "CalculateHudTouchPadPresentation(", "{Rect.X, Rect.Y, Rect.Width, Rect.Height}, bPressed",
            "if (!Pad.Valid) return;", "DrawPadRect(Pad.Background, Pad.Pressed",
            "if (Pad.Pressed) DrawPadRect(Pad.PressRail, PressedInk)",
            "FitHudTouchPadCaption(", "GetTextSize(", "if (Caption.Valid)",
            "Car->IsTouchSteeringActive()", "Car->IsTouchThrottleActive()",
            "Car->IsTouchBrakeActive()", "DrawPad(Pads.PitService, *PitPadLabel, Car->IsTouchPitHeld())",
        ):
            self.assertIn(marker, section)
        for forbidden in ("SaveRecords(", "SetGamePaused(", "SetThrottle(", "SetSteering(", "HitTestTouchControl(", "RestartRace("):
            self.assertNotIn(forbidden, section)
        self.assertIn('#include "UI/HudTouchPadPresentation.h"', hud)

    def test_registered_portable_target(self):
        cmake = (ROOT / "Tests/Standalone/CMakeLists.txt").read_text(encoding="utf-8")
        for marker in ("HudTouchPadPresentationTests.cpp", "NAME HudTouchPadPresentation", "cxx_std_20", "/W4 /WX", "-Wpedantic -Werror"):
            self.assertIn(marker, cmake)

if __name__ == "__main__":
    unittest.main()
