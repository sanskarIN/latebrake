"""Source contract checks for the actual Unreal replay bridge.

Only run in a complete LateBrake checkout, not the header-only fixture build.
The tests assert that read-only Replay Studio presentation stays physically
separated from the existing race clocks, awards and save-authority functions.
"""

from __future__ import annotations

import pathlib
import re
import unittest


ROOT = pathlib.Path(__file__).resolve().parents[2]
GAME_HEADER = ROOT / "Source/Latebrake/Public/Game/LatebrakeRaceGameMode.h"
GAME_SOURCE = ROOT / "Source/Latebrake/Private/Game/LatebrakeRaceGameMode.cpp"
FLEET_SOURCE = ROOT / "Source/Latebrake/Private/Game/LatebrakeFleetRuntime.cpp"
CAPTURE = ROOT / "Source/Latebrake/Public/Racing/FleetReplayCapture.h"
HUD = ROOT / "Source/Latebrake/Private/UI/LatebrakeRaceHUD.cpp"
BRIDGE = ROOT / "Source/Latebrake/Public/ReplayStudio/ReplayStudioNativeBridge.h"
REVIEW = ROOT / "Source/Latebrake/Public/ReplayStudio/ReplayStudioReviewSnapshot.h"


def body_after(source: str, signature: str) -> str:
    """Capture C++ body using brace matching, never an arbitrary code length."""
    start = source.find(signature)
    if start < 0:
        raise AssertionError(f"Missing native signature: {signature}")
    open_brace = source.find("{", start)
    if open_brace < 0:
        raise AssertionError(f"Missing body for {signature}")
    depth = 0
    for index in range(open_brace, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[open_brace : index + 1]
    raise AssertionError(f"Unterminated native body: {signature}")


@unittest.skipUnless(GAME_HEADER.exists(), "Requires complete Unreal checkout")
class ReplayStudioNativeSourceBindingsTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.game_header = GAME_HEADER.read_text(encoding="utf-8")
        cls.game_source = GAME_SOURCE.read_text(encoding="utf-8")
        cls.fleet_source = FLEET_SOURCE.read_text(encoding="utf-8")
        cls.capture = CAPTURE.read_text(encoding="utf-8")
        cls.hud = HUD.read_text(encoding="utf-8")
        cls.bridge = BRIDGE.read_text(encoding="utf-8")
        cls.review = REVIEW.read_text(encoding="utf-8")

    def test_capture_only_exposes_frozen_source(self):
        body = body_after(self.capture, "bool TryReadFrozenFrame(")
        self.assertIn("Finished", body)
        self.assertIn("Review.Valid", body)
        self.assertIn("Timeline.TryReadFrame", body)
        self.assertNotIn("Timeline.Record", body)
        self.assertNotIn("Simulate", body)
        self.assertNotIn("Award", body)
        self.assertNotIn("SaveGame", body)

    def test_game_mode_owns_read_only_snapshot(self):
        self.assertIn('"ReplayStudio/ReplayStudioNativeBridge.h"', self.game_header)
        self.assertIn('"ReplayStudio/ReplayStudioReviewSnapshot.h"', self.game_header)
        self.assertIn("std::unique_ptr<latebrake::studio::Session>", self.game_header)
        self.assertIn("latebrake::studio::ReviewSnapshot", self.game_header)
        self.assertIn("GetReplayStudioReview() const", self.game_header)

    def test_capture_built_only_after_finish(self):
        finish = self.game_source.find("FleetReplay.Freeze(")
        build = self.game_source.find("BuildFromFrozenCapture(FleetReplay)")
        self.assertGreaterEqual(finish, 0)
        self.assertGreater(build, finish)
        # Store the review before the existing fleet attempt terminates.
        revoke = self.game_source.find("FleetAttempt.Finish(FleetAttemptToken)", finish)
        self.assertGreater(revoke, build)
        self.assertIn("BuildReviewSnapshot", self.game_source)

    def test_begin_attempt_revokes_old_snapshot(self):
        begin = body_after(self.fleet_source,
                           "void ALatebrakeRaceGameMode::BeginExperimentalFleetAttempt()")
        self.assertIn("FleetReplay.Reset()", begin)
        self.assertIn("ReplayStudioSession.reset()", begin)
        self.assertIn("ReplayStudioFrozenReview={}", begin)

    def test_getter_fails_closed_while_driving(self):
        getter = body_after(self.fleet_source,
                            "ALatebrakeRaceGameMode::GetReplayStudioReview() const")
        self.assertIn("Race.IsFinished()", getter)
        self.assertIn("IsExperimentalFleetRequested()", getter)
        self.assertIn("ReplayStudioFrozenReview", getter)
        self.assertNotIn("Award", getter)
        self.assertNotIn("SaveGame", getter)

    def test_hud_only_reads_observations(self):
        self.assertIn("GetReplayStudioReview()", self.hud)
        self.assertIn("REPLAY STUDIO", self.hud)
        self.assertNotIn("ReplayStudioFrozenReview=", self.hud)
        self.assertIn("ValidateReviewSnapshot", self.hud)

    def test_conversion_does_not_claim_source_authenticity(self):
        conversion = body_after(self.bridge, "inline Frame ConvertPhysicalFrame(")
        self.assertIn("WorldXcm", conversion)
        self.assertIn("ActualChaosBodyObserved", conversion)
        self.assertNotIn("Grant", conversion)
        self.assertNotIn("PhysicsStep", conversion)
        self.assertIn("if(!capture.TryReadFrozenFrame", self.bridge)
        self.assertIn("session->Seal(false)", self.bridge)

    def test_review_permissions_stay_disabled(self):
        self.assertIn("bool qualifiesOfficialRaceResult=false", self.review)
        self.assertIn("bool controlsLiveRace=false", self.review)
        self.assertIn("bool changesProgressSave=false", self.review)
        self.assertIn("bool nativeEngineOriginProven=false", self.review)
        self.assertRegex(self.review, r"report\.nativeEngineOriginProven\s*\|\|\s*report\.qualifiesOfficialRaceResult")


if __name__ == "__main__":
    unittest.main()
