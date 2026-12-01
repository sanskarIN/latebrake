#include "Accessibility/AccessibilityPreferences.h"
#include "Accessibility/Diagnostics.h"
#include "Accessibility/SessionAudit.h"
#include "AccessibilityTestSupport.h"

using namespace latebrake::accessibility;
using namespace latebrake::accessibility::tests;

int main()
{
    ControlSessionAudit audit;
    Require(audit.Size() == 0, "empty audit");
    Require(audit.Record({AuditEventKind::ProfileActivated, 1.0, 1}),
            "profile activation recorded");
    Require(audit.Record({AuditEventKind::DeviceSelected, 1.1, 1, 44,
                          InputDeviceKind::Gamepad}),
            "device selection recorded");
    Require(audit.Record({AuditEventKind::AssistanceApplied, 1.2, 1}),
            "assistance recorded");
    Require(audit.Record({AuditEventKind::FocusLost, 1.3, 1}),
            "focus loss recorded");
    Require(!audit.Record({AuditEventKind::FocusGained, 1.0, 1}),
            "out-of-order timestamp rejected");
    auto summary = audit.Summary();
    Require(summary.totalEvents == 4, "summary event total");
    Require(summary.profileActivations == 1, "summary profile activation");
    Require(summary.deviceTransitions == 1, "summary device transition");
    Require(summary.assistedFrames == 1, "summary assisted frame");
    Require(summary.focusLosses == 1, "summary focus loss");
    Require(summary.firstTimestampSeconds == 1.0, "summary first timestamp");
    Require(summary.lastTimestampSeconds == 1.3, "summary last timestamp");

    for (std::size_t i = 0; i < MaximumAuditEvents + 40; ++i)
    {
        Require(audit.Record({
            AuditEventKind::SettingsChanged,
            2.0 + static_cast<double>(i) * 0.01,
            2,
        }), "ring event recorded");
    }
    Require(audit.Size() == MaximumAuditEvents, "audit ring bounded");
    Require(audit.Sequence() == MaximumAuditEvents + 44, "sequence keeps total");
    const auto* first = audit.AtOldest(0);
    const auto* last = audit.AtOldest(audit.Size() - 1);
    Require(first && last, "bounded audit endpoints available");
    Require(first->timestampSeconds > 2.0, "old audit entries evicted");
    Require(last->timestampSeconds > first->timestampSeconds, "audit chronological");
    Require(audit.AtOldest(audit.Size()) == nullptr, "out of range audit null");

    ControlProfile profile = DefaultControlProfile();
    auto diagnostic = DiagnoseProfile(profile);
    Require(!diagnostic.HasErrors(), "default profile no errors");

    profile.haptics.enabled = false;
    profile.motion = PresetMotionComfort(MotionComfortPreset::Reduced);
    profile.readability.reduceFlashing = true;
    profile.assists.steering = AssistMode::Gentle;
    profile.assists.steeringStrength = 0.2;
    diagnostic = DiagnoseProfile(profile);
    Require(!diagnostic.HasErrors(), "accessibility choices not errors");
    Require(diagnostic.CountSeverity(DiagnosticSeverity::Info) >= 4,
            "accessibility choices described");

    InputDeviceTracker tracker;
    tracker.Observe({10, InputDeviceKind::KeyboardMouse, 1.0, 1.0, true});
    tracker.Observe({20, InputDeviceKind::Gamepad, 1.2, 1.0, true});
    profile.preferredDevice = InputDeviceKind::Wheel;
    diagnostic = DiagnoseProfile(profile, &tracker);
    Require(diagnostic.CountSeverity(DiagnosticSeverity::Warning) >= 1,
            "missing preferred device warned");

    ControlProfile invalid = profile;
    invalid.bindings.RemoveAction(ControlAction::Steer);
    diagnostic = DiagnoseProfile(invalid);
    Require(diagnostic.HasErrors(), "invalid profile has errors");

    Require(DiagnosticCodeName(DiagnosticCode::ProfileInvalid) == "ProfileInvalid",
            "diagnostic code name");
    Require(DiagnosticCodeName(DiagnosticCode::None) == "None",
            "none diagnostic name");

    audit.Reset();
    Require(audit.Size() == 0 && audit.Sequence() == 0, "audit reset");
    return EXIT_SUCCESS;
}
