#include "Accessibility/AccessibilityPreferences.h"
#include "Accessibility/AccessibilityEvidence.h"
#include "Accessibility/ControlContinuity.h"
#include "Accessibility/ProfileComparison.h"
#include "Accessibility/SettingsPreviewSession.h"
#include "AccessibilityTestSupport.h"

using namespace latebrake::accessibility;
using namespace latebrake::accessibility::tests;

int main()
{
    ControlContinuityMonitor continuity;
    auto report = continuity.Observe({0.0, 0.0, 0.0, false}, 10, 1.0);
    Require(report.issue == ContinuityIssue::None, "continuity baseline");
    report = continuity.Observe({0.2, 0.2, 0.0, false}, 10, 1.1);
    Require(report.issue == ContinuityIssue::None, "normal command continuity");
    report = continuity.Observe({1.0, 0.2, 0.0, false}, 10, 1.2);
    Require(report.issue == ContinuityIssue::None,
            "exact steering threshold remains accepted");
    report = continuity.Observe({-1.0, 0.2, 0.0, false}, 10, 1.3);
    Require(report.issue == ContinuityIssue::SteeringJump,
            "large steering jump diagnosed");
    report = continuity.Observe({-1.0, 0.2, 0.0, false}, 20, 1.4);
    Require(report.issue == ContinuityIssue::DeviceSwap,
            "device swap takes precedence");
    Require(report.previousDevice == 10 && report.currentDevice == 20,
            "device swap identities");
    report = continuity.Observe({-1.0, 0.2, 0.0, false}, 20, 1.0);
    Require(report.issue == ContinuityIssue::TimeRegression,
            "continuity time regression diagnosed");
    continuity.Reset();

    ControlProfile before = DefaultControlProfile();
    ControlProfile after = before;
    Require(after.SetName("Preview"), "preview name");
    after.readability = HighReadabilityPreset();
    after.motion = PresetMotionComfort(MotionComfortPreset::Minimal);
    after.assists.steering = AssistMode::Gentle;
    after.assists.steeringStrength = 0.2;
    after.TouchRevision();
    const auto comparison = CompareProfiles(before, after);
    Require(!comparison.Equal(), "changed profiles differ");
    bool sawName = false;
    bool sawReadability = false;
    bool sawMotion = false;
    bool sawAssist = false;
    for (std::size_t i = 0; i < comparison.count; ++i)
    {
        sawName = sawName ||
            comparison.differences[i].kind == ProfileDifferenceKind::Name;
        sawReadability = sawReadability ||
            comparison.differences[i].kind == ProfileDifferenceKind::Readability;
        sawMotion = sawMotion ||
            comparison.differences[i].kind == ProfileDifferenceKind::MotionComfort;
        sawAssist = sawAssist ||
            comparison.differences[i].kind == ProfileDifferenceKind::Assistance;
    }
    Require(sawName && sawReadability && sawMotion && sawAssist,
            "comparison identifies changed preference domains");
    Require(CompareProfiles(before, before).Equal(), "same profile compares equal");

    SettingsPreviewSession preview;
    Require(preview.Begin(before, after, 10.0, 15.0),
            "settings preview starts");
    Require(preview.Preview() && preview.Preview()->name == "Preview",
            "preview profile available");
    auto state = preview.Tick(20.0);
    Require(state.active && !state.expired, "preview active before deadline");
    ControlProfile confirmed;
    Require(preview.Confirm(20.0, confirmed), "preview confirmed");
    Require(confirmed.name == "Preview", "confirmed preview returned");
    Require(!preview.Revert(confirmed), "confirmed preview no longer reverts");

    Require(preview.Begin(before, after, 30.0, 5.0),
            "second settings preview");
    state = preview.Tick(35.0);
    Require(!state.active && state.expired, "preview expires at deadline");
    ControlProfile reverted;
    Require(preview.Revert(reverted), "expired preview can revert");
    Require(reverted.name == before.name, "revert returns original");
    Require(!preview.Begin(before, before, 40.0), "no-change preview rejected");

    const auto receiptBefore = BuildAccessibilityEvidence(before);
    const auto receiptAfter = BuildAccessibilityEvidence(after);
    Require(receiptBefore.Valid(), "baseline evidence valid");
    Require(receiptAfter.Valid(), "changed evidence valid");
    Require(receiptBefore.profileValid && receiptAfter.profileValid,
            "evidence profiles valid");
    Require(receiptBefore.sourceOnly && !receiptBefore.nativeDeviceQualified,
            "evidence preserves source-only boundary");
    Require(!SameProfileEvidence(receiptBefore, receiptAfter),
            "changed profile has different evidence");
    const auto receiptBefore2 = BuildAccessibilityEvidence(before);
    Require(SameProfileEvidence(receiptBefore, receiptBefore2),
            "same profile evidence stable");

    return EXIT_SUCCESS;
}
