"""Source contract for the portable control/accessibility profile stack.

This is a static source audit only. It does not run Unreal Engine, controller
hardware, Android touch, vibration or accessibility rendering.
"""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
HEADERS = (
    "Input/InputTypes.h",
    "Input/ControlBinding.h",
    "Input/AxisCalibration.h",
    "Input/ControlProfile.h",
    "Input/BindingConflictDetector.h",
    "Input/ControlProfileValidation.h",
    "Input/InputDeviceArbitration.h",
    "Input/ControlEventNormalizer.h",
    "Input/MenuRepeatPolicy.h",
    "Input/InputDiagnostics.h",
    "Input/ControlProfileHistory.h",
    "Input/InputBindingEditor.h",
    "Input/ControlProfileCodec.h",
    "Input/HumanInputPipeline.h",
    "Input/ControlPresetCatalog.h",
    "Input/ControlProfileDiff.h",
    "Input/BindingCaptureSession.h",
    "Input/HumanControlFrame.h",
    "Input/ControlProfileLibrary.h",
    "UI/AccessibilityPreferences.h",
    "UI/AccessibleActionHold.h",
    "UI/AccessibilityFocusNavigation.h",
)
TEST_SUFFIXES = (
    "InputControlProfileCore",
    "InputAxisCalibration",
    "InputProfileCodec",
    "InputDeviceArbitration",
    "InputPipelineAndRepeat",
    "InputProfileEditing",
    "InputControlStress",
    "InputBindingCaptureFrame",
    "InputProfileLibraryFocus",
)


class ControlAccessibilitySourceBindingsTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cmake = (ROOT / "Tests/Standalone/CMakeLists.txt").read_text(
            encoding="utf-8"
        )
        cls.qa = (ROOT / "docs/CONTROL_ACCESSIBILITY_PROFILE_QA.md").read_text(
            encoding="utf-8"
        )

    def test_all_portable_headers_exist_without_unreal_dependencies(self):
        forbidden = (
            "CoreMinimal.h",
            "Engine/",
            "GameFramework/",
            "EnhancedInput",
            "InputCoreTypes.h",
            ".generated.h",
        )
        for relative in HEADERS:
            path = ROOT / "Source/Latebrake/Public" / relative
            self.assertTrue(path.is_file(), relative)
            text = path.read_text(encoding="utf-8")
            for marker in forbidden:
                self.assertNotIn(marker, text, f"{relative}: {marker}")

    def test_every_regression_is_registered_strictly(self):
        for suffix in TEST_SUFFIXES:
            self.assertIn(
                f"add_latebrake_portable_research_test({suffix})",
                self.cmake,
            )
            self.assertTrue(
                (ROOT / "Tests/Standalone" / f"{suffix}Tests.cpp").is_file(),
                suffix,
            )
        self.assertIn("-Werror", self.cmake)
        self.assertIn("/WX", self.cmake)

    def test_profile_codec_and_handoff_fail_closed_contracts_exist(self):
        codec = (ROOT / "Source/Latebrake/Public/Input/ControlProfileCodec.h").read_text(
            encoding="utf-8"
        )
        handoff = (
            ROOT / "Source/Latebrake/Public/Input/InputDeviceArbitration.h"
        ).read_text(encoding="utf-8")
        validation = (
            ROOT / "Source/Latebrake/Public/Input/ControlProfileValidation.h"
        ).read_text(encoding="utf-8")
        for marker in (
            "InvalidChecksum",
            "UnsupportedArchiveVersion",
            "ValidationFailed",
            "reader.Offset() != payload.size()",
        ):
            self.assertIn(marker, codec)
        for marker in (
            "RequireNeutralBeforeSwitch",
            "WaitingForNeutral",
            "FocusRestored",
            "neutralBeforeEvent",
        ):
            self.assertIn(marker, handoff)
        self.assertIn("DetectBindingConflicts", validation)

    def test_qa_keeps_native_and_device_claims_unverified(self):
        for marker in (
            "source-only",
            "not verified",
            "Unreal",
            "controller",
            "Android",
            "vibration",
            "installed",
        ):
            self.assertIn(marker.lower(), self.qa.lower())


if __name__ == "__main__":
    unittest.main()
