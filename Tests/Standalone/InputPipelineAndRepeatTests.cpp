#include "InputControlTestFixtures.h"
#include "Input/HumanInputPipeline.h"
#include "Input/MenuRepeatPolicy.h"
#include "UI/AccessibleActionHold.h"

#include <cstdlib>
#include <iostream>

namespace
{
using namespace latebrake;
using namespace input_test;

void Require(bool value, const char* message)
{
    if (!value)
    {
        std::cerr << "InputPipelineAndRepeat: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void DrivingPipeline()
{
    const auto layout = Layout();
    const auto profile = Profile();
    HumanInputPipeline pipeline;
    Require(pipeline.Connect(InputDeviceKind::KeyboardMouse),
            "connect keyboard");
    Require(pipeline.Connect(InputDeviceKind::Gamepad),
            "connect gamepad");

    auto intent = pipeline.Process(
        Event(layout.KeyboardThrottle, 1, 1.0, 1.0, true),
        profile, InputContext::Driving);
    Require(intent.Valid &&
            intent.Action == InputAction::Throttle &&
            intent.Value == 1.0,
            "keyboard throttle normalized");

    intent = pipeline.Process(
        Event(layout.KeyboardThrottle, 2, 1.1, 0.0, false),
        profile, InputContext::Driving);
    Require(intent.Valid && intent.Value == 0.0 && !intent.Pressed,
            "keyboard throttle release");

    intent = pipeline.Process(
        Event(layout.KeyboardMenuNext, 3, 1.2, 1.0, true),
        profile, InputContext::Driving);
    Require(!intent.Valid, "menu binding denied in driving context");

    const auto readout = pipeline.Readout();
    Require(readout.DeliveredIntents == 2, "only valid intents delivered");
    Require(readout.Diagnostics.Count(
                InputDiagnosticEvent::AcceptedIntent) == 2,
            "accepted diagnostics");
    Require(readout.Diagnostics.Count(
                InputDiagnosticEvent::RejectedIntent) == 1,
            "rejected diagnostics");
}

void FocusPipeline()
{
    const auto layout = Layout();
    const auto profile = Profile();
    HumanInputPipeline pipeline;
    Require(pipeline.Connect(InputDeviceKind::KeyboardMouse), "connect");
    Require(pipeline.Process(
                Event(layout.KeyboardThrottle, 1, 1.0, 1.0, true),
                profile, InputContext::Driving).Valid,
            "initial throttle");

    pipeline.FocusLost();
    Require(!pipeline.Process(
                Event(layout.KeyboardThrottle, 2, 1.1, 1.0, true),
                profile, InputContext::Driving).Valid,
            "focus-out denied");
    pipeline.FocusRestored(2.0);
    Require(!pipeline.Process(
                Event(layout.KeyboardThrottle, 3, 2.05, 1.0, true),
                profile, InputContext::Driving).Valid,
            "held command denied after restore");
    Require(pipeline.Process(
                Event(layout.KeyboardThrottle, 4, 2.10, 0.0, false),
                profile, InputContext::Driving).Valid,
            "neutral release admitted");
    Require(pipeline.Process(
                Event(layout.KeyboardThrottle, 5, 2.25, 0.0, false),
                profile, InputContext::Driving).Valid,
            "neutral hold admitted");
    Require(pipeline.Process(
                Event(layout.KeyboardThrottle, 6, 2.30, 1.0, true),
                profile, InputContext::Driving).Valid,
            "fresh throttle after neutral");
}

ControlIntent MenuIntent(
    InputAction action, std::uint64_t sequence,
    double seconds, bool pressed, bool repeated = false)
{
    ControlIntent intent;
    intent.Action = action;
    intent.Device = InputDeviceKind::KeyboardMouse;
    intent.Sequence = sequence;
    intent.MonotonicSeconds = seconds;
    intent.Value = pressed ? 1.0 : 0.0;
    intent.Pressed = pressed;
    intent.RepeatedByPlatform = repeated;
    intent.Valid = true;
    return intent;
}

void RepeatPolicy()
{
    MenuRepeatPolicy repeat;
    auto pulse = repeat.Observe(
        MenuIntent(InputAction::MenuNext, 1, 0.0, true));
    Require(pulse.Valid && pulse.Initial && pulse.RepeatIndex == 0,
            "initial menu pulse");
    Require(!repeat.Tick(0.20).Valid, "before initial delay");
    pulse = repeat.Tick(0.41);
    Require(pulse.Valid && !pulse.Initial && pulse.RepeatIndex == 1,
            "first owned repeat");
    Require(!repeat.Tick(0.45).Valid, "repeat interval");
    pulse = repeat.Tick(0.54);
    Require(pulse.Valid && pulse.RepeatIndex == 2,
            "second repeat");

    Require(!repeat.Observe(
                MenuIntent(InputAction::MenuNext, 2, 0.55, true, true)).Valid,
            "platform repeat ignored");
    Require(!repeat.Observe(
                MenuIntent(InputAction::MenuNext, 3, 0.60, false)).Valid,
            "release no pulse");
    Require(!repeat.IsHeld(), "release clears hold");

    pulse = repeat.Observe(
        MenuIntent(InputAction::MenuConfirm, 4, 1.0, true));
    Require(pulse.Valid && pulse.Initial,
            "nonrepeatable confirm emits once");
    Require(!repeat.Tick(2.0).Valid,
            "nonrepeatable action never ticks");
}

void HoldToConfirm()
{
    AccessibilityPreferences preferences;
    preferences.MenuHoldSeconds = 0.40;
    preferences.ConfirmDestructiveActions = true;
    Require(preferences.Valid(), "hold preferences");

    AccessibleActionHold hold;
    Require(!hold.Observe(
                MenuIntent(InputAction::Restart, 1, 1.0, true),
                preferences),
            "restart hold begins");
    Require(!hold.Observe(
                MenuIntent(InputAction::Restart, 2, 1.2, true),
                preferences),
            "restart not ready early");
    Require(hold.Observe(
                MenuIntent(InputAction::Restart, 3, 1.41, true),
                preferences),
            "restart ready after hold");
    Require(hold.Readout().Ready, "hold readout ready");
    Require(!hold.Observe(
                MenuIntent(InputAction::Restart, 4, 1.5, false),
                preferences),
            "release clears permit");
    Require(!hold.Readout().Tracking, "release clears tracking");

    preferences.ConfirmDestructiveActions = false;
    Require(hold.Observe(
                MenuIntent(InputAction::GarageBuy, 5, 2.0, true),
                preferences),
            "disabled confirmation is immediate");
    Require(!hold.Observe(
                MenuIntent(InputAction::MenuConfirm, 6, 2.1, true),
                preferences),
            "ordinary menu action outside destructive hold");
}
} // namespace

int main()
{
    DrivingPipeline();
    FocusPipeline();
    RepeatPolicy();
    HoldToConfirm();
    std::cout << "Input pipeline and repeat tests passed.\n";
    return EXIT_SUCCESS;
}
