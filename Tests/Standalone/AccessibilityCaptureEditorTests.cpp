#include "Accessibility/InputCapture.h"
#include "Accessibility/ProfileEditor.h"
#include "AccessibilityTestSupport.h"

using namespace latebrake::accessibility;
using namespace latebrake::accessibility::tests;

int main()
{
    BindingMap bindings = DefaultKeyboardBindings();
    RebindingCapture capture;
    CaptureConfig config;
    config.device = InputDeviceKind::Gamepad;
    config.context = BindingContext::Driving;
    config.action = ControlAction::Steer;
    config.startSeconds = 1.0;
    config.timeoutSeconds = 5.0;

    Require(capture.Begin(config, &bindings), "axis capture started");
    Require(capture.State() == CaptureState::WaitingForNeutral,
            "axis capture waits for neutral");
    auto result = capture.Observe({
        GamepadAxis(7), 0.6, false, 1.1
    });
    Require(!result.completed, "movement before neutral ignored");
    result = capture.Observe({
        GamepadAxis(7), 0.02, false, 1.2
    });
    Require(capture.State() == CaptureState::Listening,
            "neutral arms capture");
    result = capture.Observe({
        GamepadAxis(7), -0.7, false, 1.3
    });
    Require(result.accepted && result.completed, "axis captured");
    Require(result.binding.action == ControlAction::Steer, "capture action");
    Require(result.binding.signal == GamepadAxis(7), "capture signal");
    Require(result.binding.inverted, "negative capture records inversion");

    capture.Reset();
    config.action = ControlAction::Nitro;
    config.allowAxes = false;
    config.allowButtons = true;
    Require(capture.Begin(config, &bindings), "button capture started");
    Require(capture.State() == CaptureState::Listening, "button immediately listens");
    result = capture.Observe({
        GamepadButton(5), 0.0, false, 1.1
    });
    Require(!result.completed, "release does not capture");
    result = capture.Observe({
        GamepadButton(5), 1.0, true, 1.2
    });
    Require(result.accepted, "button press captured");
    Require(!result.binding.inverted, "button not inverted");

    capture.Reset();
    config.device = InputDeviceKind::KeyboardMouse;
    config.action = ControlAction::Nitro;
    Require(capture.Begin(config, &bindings), "keyboard capture started");
    result = capture.Observe({Key(1), 1.0, true, 1.1});
    Require(result.completed && !result.accepted, "reserved signal rejected");
    Require(result.reject == CaptureRejectReason::ReservedSignal,
            "reserved rejection reason");

    capture.Reset();
    config.action = ControlAction::Brake;
    Require(capture.Begin(config, &bindings), "duplicate capture started");
    result = capture.Observe({Key(87), 1.0, true, 1.1});
    Require(result.completed && !result.accepted, "duplicate rejected");
    Require(result.reject == CaptureRejectReason::Duplicate, "duplicate reason");
    Require(result.conflict.HasConflict(), "duplicate conflict returned");

    capture.Reset();
    config.startSeconds = 10.0;
    config.timeoutSeconds = 2.0;
    Require(capture.Begin(config), "timeout capture started");
    result = capture.Tick(12.1);
    Require(result.completed && result.state == CaptureState::TimedOut,
            "capture timeout");
    result = capture.Observe({Key(90), 1.0, true, 12.2});
    Require(result.state == CaptureState::TimedOut, "terminal capture immutable");

    ControlProfile base = DefaultControlProfile();
    ControlProfileEditor editor;
    Require(editor.Begin(base), "editor begins valid profile");
    Require(editor.Active() && !editor.Dirty(), "editor clean initially");
    Require(editor.Rename("Accessible Controls") == EditResult::Applied,
            "rename staged");
    Require(editor.Dirty(), "rename marks dirty");

    const auto throttle = editor.Preview()->bindings.Find(
        ControlAction::Throttle,
        InputDeviceKind::KeyboardMouse,
        BindingContext::Driving);
    Require(throttle.has_value(), "editor throttle located");
    Require(editor.ReplaceBinding(*throttle, {
        ControlAction::Throttle,
        BindingContext::Driving,
        Key(85),
        false,
        1.0,
    }) == EditResult::Applied, "binding replacement staged");
    Require(editor.ReplaceBinding(*throttle, {
        ControlAction::Throttle,
        BindingContext::Driving,
        Key(83),
        false,
        1.0,
    }) == EditResult::Conflict, "conflicting edit rejected");

    auto readability = HighReadabilityPreset();
    Require(editor.SetReadability(readability) == EditResult::Applied,
            "readability staged");
    auto motion = PresetMotionComfort(MotionComfortPreset::Minimal);
    Require(editor.SetMotionComfort(motion) == EditResult::Applied,
            "motion staged");
    HapticPreferences haptics;
    haptics.masterStrength = 0.5;
    Require(editor.SetHaptics(haptics) == EditResult::Applied,
            "haptics staged");
    AssistPreferences assists;
    assists.steering = AssistMode::Gentle;
    assists.steeringStrength = 0.2;
    Require(editor.SetAssists(assists) == EditResult::Applied,
            "assistance staged");
    Require(editor.SetPreferredDevice(InputDeviceKind::Gamepad) == EditResult::Applied,
            "preferred device staged");

    ControlProfile committed;
    Require(editor.Commit(committed), "editor commit valid");
    Require(committed.name == "Accessible Controls", "committed name");
    Require(committed.readability.reduceFlashing, "committed readability");
    Require(committed.motion.horizonLock, "committed motion");
    Require(committed.haptics.masterStrength == 0.5, "committed haptics");
    Require(committed.assists.steering == AssistMode::Gentle,
            "committed assist");
    Require(committed.preferredDevice == InputDeviceKind::Gamepad,
            "committed preferred device");
    Require(!editor.Dirty(), "commit clears dirty");
    Require(!editor.Commit(committed), "no-change commit rejected");

    ControlProfileEditor invalidEditor;
    Require(invalidEditor.Begin(base), "invalid edit session begins");
    const auto brake = invalidEditor.Preview()->bindings.Find(
        ControlAction::Brake,
        InputDeviceKind::KeyboardMouse,
        BindingContext::Driving);
    Require(brake.has_value(), "brake located");
    Require(invalidEditor.RemoveBinding(*brake) == EditResult::Applied,
            "required brake can be staged for UI feedback");
    Require(!invalidEditor.Validate().Ok(), "invalid staged profile diagnosed");
    Require(!invalidEditor.Commit(committed), "invalid staged profile cannot commit");
    invalidEditor.Cancel();
    Require(!invalidEditor.Active(), "cancel ends editor");

    return EXIT_SUCCESS;
}
