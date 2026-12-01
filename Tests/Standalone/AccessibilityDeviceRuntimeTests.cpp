#include "Accessibility/DeviceTracker.h"
#include "Accessibility/RuntimeResolver.h"
#include "AccessibilityTestSupport.h"

#include <cmath>
#include <limits>

using namespace latebrake::accessibility;
using namespace latebrake::accessibility::tests;

int main()
{
    InputDeviceTracker tracker;
    auto selected = tracker.Observe({10, InputDeviceKind::KeyboardMouse, 1.0, 1.0, true});
    Require(selected.valid && selected.changed, "first device selected");
    Require(selected.reason == DeviceTransitionReason::FirstInput, "first-input reason");
    Require(tracker.SelectedToken() == 10, "keyboard selected");

    selected = tracker.Observe({20, InputDeviceKind::Gamepad, 1.02, 0.2, true});
    Require(selected.valid && !selected.changed, "too-soon pad does not steal");
    Require(tracker.SelectedToken() == 10, "keyboard remains selected");
    selected = tracker.Observe({20, InputDeviceKind::Gamepad, 1.2, 0.8, true});
    Require(selected.changed && tracker.SelectedToken() == 20,
            "recent active pad takes selection");
    Require(tracker.ConnectedCount() == 2, "two connected devices");

    selected = tracker.Prefer(10);
    Require(selected.valid && selected.changed, "explicit keyboard preference");
    Require(selected.reason == DeviceTransitionReason::ExplicitPreference,
            "explicit preference reason");
    tracker.SetFocus(false);
    Require(tracker.SelectedToken() == 0, "focus loss clears selection");
    Require(!tracker.Observe({20, InputDeviceKind::Gamepad, 2.0, 1.0, true}).valid,
            "unfocused observations do not select");
    tracker.SetFocus(true);
    selected = tracker.Observe({20, InputDeviceKind::Gamepad, 2.1, 1.0, true});
    Require(selected.valid && selected.changed, "focus restore permits selection");
    selected = tracker.Observe({20, InputDeviceKind::Gamepad, 2.2, 0.0, false});
    Require(selected.changed && selected.reason == DeviceTransitionReason::DeviceDisconnected,
            "selected disconnect transitions");
    Require(tracker.SelectedToken() == 10, "fallback to connected keyboard");

    ControlProfile profile = ProfileWithGamepadBindings();
    Require(CanActivateProfile(profile), "gamepad profile valid");
    ControlRuntimeResolver resolver;
    Require(resolver.BindProfile(profile), "resolver binds profile");
    resolver.SetContext(BindingContext::Driving);

    Require(resolver.Observe(RawAxis(1, 0.5, 1.0)), "steer signal matched");
    const auto* steer = resolver.Actions().Get(ControlAction::Steer);
    Require(steer && steer->active && steer->analog > 0.0, "steer action populated");
    Require(resolver.Observe(RawAxis(2, 0.75, 1.1)), "throttle matched");
    Require(resolver.Observe(RawAxis(3, 0.4, 1.2)), "brake matched");
    Require(resolver.Observe(RawButton(4, true, 1.3)), "handbrake matched");
    auto command = resolver.DriverCommandFromActions();
    Require(command.steering > 0.0, "runtime steering command");
    Require(command.throttle > 0.0, "runtime throttle command");
    Require(command.brake > 0.0, "runtime brake command");
    Require(command.handbrake, "runtime handbrake command");

    Require(!resolver.Observe(RawAxis(1, -0.5, 1.0)), "stale timestamp rejected");
    Require(resolver.DriverCommandFromActions().steering == command.steering,
            "stale signal cannot mutate state");

    resolver.SetContext(BindingContext::Menu);
    Require(resolver.DriverCommandFromActions().throttle == 0.0,
            "context switch clears driving actions");
    Require(resolver.Observe(RawButton(10, true, 2.0)), "menu accept matched");
    const auto* accept = resolver.Actions().Get(ControlAction::MenuAccept);
    Require(accept && accept->active, "menu accept action active");
    Require(!resolver.Observe(RawAxis(1, 1.0, 2.1)),
            "driving-only steer ignored in menu");

    resolver.SetFocus(false);
    Require(resolver.Actions().Get(ControlAction::MenuAccept) == nullptr,
            "focus loss clears actions");
    Require(!resolver.Observe(RawButton(10, true, 2.2)), "focus loss blocks input");
    resolver.SetFocus(true);
    resolver.SetContext(BindingContext::Driving);
    Require(resolver.Observe(RawAxis(2, 1.0, 2.3)), "input resumes");
    resolver.DisconnectDevice(100, InputDeviceKind::Gamepad, 2.4);
    Require(resolver.DriverCommandFromActions().throttle == 0.0,
            "disconnect clears device-owned actions");

    ControlProfile bad = profile;
    bad.bindings.RemoveAction(ControlAction::Brake);
    Require(!resolver.BindProfile(bad), "invalid profile not rebound");

    return EXIT_SUCCESS;
}
