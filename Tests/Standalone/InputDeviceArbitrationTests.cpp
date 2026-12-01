#include "InputControlTestFixtures.h"
#include "Input/InputDeviceArbitration.h"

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
        std::cerr << "InputDeviceArbitration: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void NeutralHandoffAndCooldown()
{
    InputDeviceArbitrator devices;
    const auto layout = Layout();
    Require(devices.Connect(InputDeviceKind::KeyboardMouse),
            "connect keyboard");
    Require(devices.Connect(InputDeviceKind::Gamepad),
            "connect gamepad");
    Require(devices.Readout().Active == InputDeviceKind::KeyboardMouse,
            "first connected device active");

    Require(!devices.Observe(Event(
                layout.GamepadSteer, 1, 1.00, 0.0, false)),
            "foreign neutral is witness, not authority");
    Require(!devices.Observe(Event(
                layout.GamepadSteer, 2, 1.15, 0.0, false)),
            "foreign neutral still no authority");
    Require(devices.Observe(Event(
                layout.GamepadSteer, 3, 1.20, 0.55, true)),
            "neutral-qualified gamepad handoff");
    Require(devices.Readout().Active == InputDeviceKind::Gamepad,
            "gamepad active");
    Require(devices.Readout().Switches == 1, "switch counted");

    Require(!devices.Observe(Event(
                layout.KeyboardThrottle, 4, 1.30, 0.0, false)),
            "keyboard starts neutral witness");
    Require(!devices.Observe(Event(
                layout.KeyboardThrottle, 5, 1.45, 0.0, false)),
            "keyboard neutral confirmed but not active");
    Require(!devices.Observe(Event(
                layout.KeyboardThrottle, 6, 1.50, 1.0, true)),
            "cooldown blocks immediate switch");

    Require(!devices.Observe(Event(
                layout.KeyboardThrottle, 7, 1.70, 0.0, false)),
            "new neutral witness after rejected press");
    Require(!devices.Observe(Event(
                layout.KeyboardThrottle, 8, 1.85, 0.0, false)),
            "new neutral window qualified");
    Require(devices.Observe(Event(
                layout.KeyboardThrottle, 9, 1.90, 1.0, true)),
            "keyboard switches after cooldown");
    Require(devices.Readout().Active == InputDeviceKind::KeyboardMouse,
            "keyboard active again");
    Require(devices.Readout().Switches == 2, "second switch counted");
}

void FocusRequiresNeutral()
{
    InputDeviceArbitrator devices;
    const auto layout = Layout();
    Require(devices.Connect(InputDeviceKind::Gamepad), "connect gamepad");
    Require(devices.Observe(Event(
                layout.GamepadSteer, 1, 1.0, 0.4, true)),
            "active gamepad event");

    devices.FocusLost();
    Require(!devices.Readout().Focused, "focus lost");
    Require(!devices.Observe(Event(
                layout.GamepadSteer, 2, 1.1, 0.8, true)),
            "focused-out input denied");

    devices.FocusRestored(2.0);
    Require(devices.Readout().Focused &&
            devices.Readout().WaitingForNeutral,
            "focus restore latches neutral requirement");
    Require(!devices.Observe(Event(
                layout.GamepadSteer, 3, 2.05, 0.8, true)),
            "held steering cannot resume");
    Require(devices.Observe(Event(
                layout.GamepadSteer, 4, 2.10, 0.0, false)),
            "first neutral sample accepted");
    Require(devices.Readout().WaitingForNeutral,
            "neutral duration still required");
    Require(devices.Observe(Event(
                layout.GamepadSteer, 5, 2.25, 0.0, false)),
            "continuous neutral sample");
    Require(!devices.Readout().WaitingForNeutral,
            "neutral latch cleared");
    Require(devices.Observe(Event(
                layout.GamepadSteer, 6, 2.30, -0.7, true)),
            "fresh steering accepted after neutral");
}

void DisconnectAndSequenceSafety()
{
    InputDeviceArbitrator devices;
    const auto layout = Layout();
    Require(devices.Connect(InputDeviceKind::KeyboardMouse), "keyboard");
    Require(devices.Connect(InputDeviceKind::Gamepad), "gamepad");
    Require(devices.Observe(Event(
                layout.KeyboardPause, 10, 5.0, 1.0, true)),
            "keyboard action");
    Require(!devices.Observe(Event(
                layout.KeyboardPause, 10, 5.1, 1.0, true)),
            "duplicate sequence denied");
    Require(devices.Disconnect(
                InputDeviceKind::KeyboardMouse, 5.2),
            "disconnect active");
    Require(devices.Readout().Active == InputDeviceKind::Gamepad,
            "connected replacement selected");
    Require(!devices.IsConnected(InputDeviceKind::KeyboardMouse),
            "keyboard disconnected");
    Require(!devices.Disconnect(
                InputDeviceKind::Unknown, 5.3),
            "unknown disconnect denied");
}
} // namespace

int main()
{
    NeutralHandoffAndCooldown();
    FocusRequiresNeutral();
    DisconnectAndSequenceSafety();
    std::cout << "Input device arbitration tests passed.\n";
    return EXIT_SUCCESS;
}
