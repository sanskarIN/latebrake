#pragma once
#include "Accessibility/ControlProfile.h"
#include "Accessibility/RuntimeResolver.h"

#include <cstdlib>
#include <iostream>
#include <string_view>

namespace latebrake::accessibility::tests
{
inline void Require(bool condition, std::string_view message)
{
    if (!condition)
    {
        std::cerr << "Accessibility test failure: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

inline SignalId Key(std::uint16_t code) noexcept
{
    return {
        InputDeviceKind::KeyboardMouse,
        InputSignalKind::Button,
        code,
        0,
    };
}

inline SignalId GamepadButton(std::uint16_t code) noexcept
{
    return {
        InputDeviceKind::Gamepad,
        InputSignalKind::Button,
        code,
        0,
    };
}

inline SignalId GamepadAxis(std::uint16_t code) noexcept
{
    return {
        InputDeviceKind::Gamepad,
        InputSignalKind::Axis,
        code,
        0,
    };
}

inline ControlProfile ProfileWithGamepadBindings()
{
    ControlProfile profile = DefaultControlProfile();
    profile.name = "Gamepad";
    profile.bindings.Clear();
    profile.bindings.Add({
        ControlAction::Throttle,
        BindingContext::Driving,
        GamepadAxis(2),
        false,
        1.0,
    });
    profile.bindings.Add({
        ControlAction::Brake,
        BindingContext::Driving,
        GamepadAxis(3),
        false,
        1.0,
    });
    profile.bindings.Add({
        ControlAction::Steer,
        BindingContext::Driving,
        GamepadAxis(1),
        false,
        1.0,
    });
    profile.bindings.Add({
        ControlAction::Handbrake,
        BindingContext::Driving,
        GamepadButton(4),
        false,
        1.0,
    });
    profile.bindings.Add({
        ControlAction::MenuAccept,
        BindingContext::Menu,
        GamepadButton(10),
        false,
        1.0,
    });
    profile.bindings.Add({
        ControlAction::MenuBack,
        BindingContext::Menu,
        GamepadButton(11),
        false,
        1.0,
    });
    profile.preferredDevice = InputDeviceKind::Gamepad;
    profile.revision = 4;
    return profile;
}

inline RawSignal RawAxis(
    std::uint16_t code,
    double value,
    double time,
    std::uint64_t token = 100) noexcept
{
    return {
        GamepadAxis(code),
        value,
        false,
        time,
        token,
    };
}

inline RawSignal RawButton(
    std::uint16_t code,
    bool pressed,
    double time,
    std::uint64_t token = 100) noexcept
{
    return {
        GamepadButton(code),
        pressed ? 1.0 : 0.0,
        pressed,
        time,
        token,
    };
}
} // namespace latebrake::accessibility::tests
