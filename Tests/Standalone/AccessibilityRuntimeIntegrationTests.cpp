#include "Accessibility/AccessibilityRuntime.h"
#include "AccessibilityTestSupport.h"

#include <cmath>

using namespace latebrake::accessibility;
using namespace latebrake::accessibility::tests;

int main()
{
    ControlProfile profile = ProfileWithGamepadBindings();
    profile.readability = HighReadabilityPreset();
    profile.motion = PresetMotionComfort(MotionComfortPreset::Reduced);
    profile.haptics.masterStrength = 0.8;
    profile.assists.steering = AssistMode::Gentle;
    profile.assists.steeringStrength = 0.2;
    profile.assists.throttle = AssistMode::Moderate;
    profile.assists.throttleSmoothing = 0.4;
    profile.assists.braking = AssistMode::Moderate;
    profile.assists.brakeSupport = 0.4;
    Require(CanActivateProfile(profile), "integration profile valid");

    AccessibilityRuntime runtime;
    Require(runtime.Initialize(profile, 0.0), "runtime initialized");
    Require(runtime.Initialized(), "runtime reports initialized");
    Require(runtime.HasFocus(), "runtime starts focused");
    Require(runtime.Audit().Size() == 1, "profile activation audited");

    Require(runtime.ObserveSignal(RawAxis(1, 0.8, 0.1)), "steering observed");
    Require(runtime.ObserveSignal(RawAxis(2, 1.0, 0.2)), "throttle observed");
    Require(runtime.ObserveSignal(RawAxis(3, 0.1, 0.3)), "brake observed");
    Require(runtime.ObserveSignal(RawButton(4, false, 0.4)), "handbrake release observed");

    AccessibilityFrameInput frame;
    frame.timestampSeconds = 0.5;
    frame.deltaSeconds = 1.0 / 60.0;
    frame.raceActive = true;
    frame.playerControl = true;
    frame.assistance.recommendedSteering = 0.2;
    frame.assistance.recommendedThrottleCeiling = 0.6;
    frame.assistance.recommendedBrakeFloor = 0.5;
    frame.assistance.steeringQualified = true;
    frame.assistance.throttleQualified = true;
    frame.assistance.brakeQualified = true;
    frame.engineHapticDemand = 0.5;
    frame.roadHapticDemand = 0.25;
    frame.impactHapticDemand = 0.0;

    auto output = runtime.ResolveFrame(frame);
    Require(output.valid, "resolved frame valid");
    Require(output.rawCommand.steering > 0.0, "raw steering present");
    Require(output.rawCommand.throttle > 0.0, "raw throttle present");
    Require(output.assistance.qualified, "assistance qualified");
    Require(output.command.steering < output.rawCommand.steering,
            "steering nudged toward recommendation");
    Require(output.command.throttle <= output.rawCommand.throttle,
            "assistance does not increase throttle");
    Require(output.command.brake >= output.rawCommand.brake,
            "assistance does not reduce brake");
    Require(output.haptics.active, "haptics active");
    Require(output.motion.valid && output.readability.valid,
            "presentation preferences resolved");
    Require(output.readability.reduceFlashing, "flash preference retained");

    auto auditSummary = runtime.Audit().Summary();
    Require(auditSummary.deviceTransitions == 1, "first device transition audited");
    Require(auditSummary.assistedFrames == 1, "assisted frame audited");

    runtime.SetFocus(false, 0.6);
    Require(!runtime.HasFocus(), "focus lost");
    Require(!runtime.ObserveSignal(RawAxis(2, 1.0, 0.7)), "unfocused signal blocked");
    frame.timestampSeconds = 0.8;
    Require(!runtime.ResolveFrame(frame).valid, "unfocused frame blocked");
    runtime.SetFocus(true, 0.9);
    Require(runtime.HasFocus(), "focus restored");

    Require(runtime.ObserveSignal(RawAxis(2, 0.7, 1.0)), "post-focus throttle");
    output = runtime.ResolveFrame({
        1.1,
        1.0 / 60.0,
        frame.assistance,
        0.2,
        0.0,
        0.0,
        true,
        true,
    });
    Require(output.valid, "post-focus frame valid");

    ControlProfile second = runtime.Profile();
    Require(second.SetName("Reduced Motion Race"), "second profile named");
    second.motion = PresetMotionComfort(MotionComfortPreset::Minimal);
    second.readability.textScale = TextScalePreset::ExtraLarge;
    second.TouchRevision();
    Require(runtime.ApplyProfile(second, 1.2), "second profile applied");
    Require(runtime.Profile().name == "Reduced Motion Race", "second profile active");

    output = runtime.ResolveFrame({
        1.3,
        1.0 / 60.0,
        {},
        0.0,
        0.0,
        0.0,
        true,
        true,
    });
    Require(output.motion.horizonLock, "minimal motion horizon locked");
    Require(output.motion.cameraShakeScale == 0.0, "minimal motion shake zero");
    Require(output.readability.textScale == 1.5, "extra large text resolved");

    Require(runtime.UndoProfile(1.4), "profile undo");
    Require(runtime.Profile().name == "Gamepad", "undo restored original profile");
    Require(runtime.RedoProfile(1.5), "profile redo");
    Require(runtime.Profile().name == "Reduced Motion Race", "redo restored second");

    runtime.DisconnectDevice(100, InputDeviceKind::Gamepad, 1.6);
    Require(runtime.Resolver().DriverCommandFromActions().throttle == 0.0,
            "disconnect clears active command");

    auto diagnostics = runtime.Diagnostics();
    Require(!diagnostics.HasErrors(), "runtime profile diagnostics clean");

    ControlProfile invalid = runtime.Profile();
    invalid.bindings.RemoveAction(ControlAction::Brake);
    Require(!runtime.ApplyProfile(invalid, 1.7), "invalid profile rejected");
    Require(runtime.Profile().name == "Reduced Motion Race",
            "rejected profile cannot replace active one");

    auditSummary = runtime.Audit().Summary();
    Require(auditSummary.profileActivations >= 4,
            "initial/apply/undo/redo activations audited");
    Require(auditSummary.rejectedProfiles >= 1, "rejected profile audited");
    Require(auditSummary.focusLosses == 1, "focus loss counted");
    Require(auditSummary.deviceTransitions >= 2, "disconnect counted as transition");

    return EXIT_SUCCESS;
}
