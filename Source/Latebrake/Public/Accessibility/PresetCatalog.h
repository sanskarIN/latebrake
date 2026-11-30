#pragma once

#include "Accessibility/AccessibilityPreferences.h"
#include "Accessibility/ControlProfile.h"

#include <cstdint>
#include <string_view>

namespace latebrake::accessibility
{
enum class ControlPresetId : std::uint8_t
{
    KeyboardDefault,
    GamepadDefault,
    GamepadLowMotion,
    WheelDefault,
    HighReadability,
};

struct ControlPresetDescription final
{
    ControlPresetId id = ControlPresetId::KeyboardDefault;
    std::string_view name{};
    std::string_view summary{};
};

inline constexpr ControlPresetDescription DescribePreset(
    ControlPresetId id) noexcept
{
    switch (id)
    {
        case ControlPresetId::KeyboardDefault:
            return {id, "Keyboard Default", "Keyboard driving with standard presentation"};
        case ControlPresetId::GamepadDefault:
            return {id, "Gamepad Default", "Analog steering, throttle and brake"};
        case ControlPresetId::GamepadLowMotion:
            return {id, "Gamepad Low Motion", "Gamepad controls with reduced camera motion"};
        case ControlPresetId::WheelDefault:
            return {id, "Wheel Default", "Wheel and pedal calibration baseline"};
        case ControlPresetId::HighReadability:
            return {id, "High Readability", "Larger text, contrast and reduced flashing"};
    }
    return {};
}

inline BindingMap DefaultGamepadBindings() noexcept
{
    BindingMap map;
    const auto axis = [](std::uint16_t code) noexcept {
        return SignalId{
            InputDeviceKind::Gamepad,
            InputSignalKind::Axis,
            code,
            0,
        };
    };
    const auto button = [](std::uint16_t code) noexcept {
        return SignalId{
            InputDeviceKind::Gamepad,
            InputSignalKind::Button,
            code,
            0,
        };
    };
    map.Add({ControlAction::Steer, BindingContext::Driving, axis(1), false, 1.0});
    map.Add({ControlAction::Throttle, BindingContext::Driving, axis(2), false, 1.0});
    map.Add({ControlAction::Brake, BindingContext::Driving, axis(3), false, 1.0});
    map.Add({ControlAction::Handbrake, BindingContext::Driving, button(4), false, 1.0});
    map.Add({ControlAction::Nitro, BindingContext::Driving, button(5), false, 1.0});
    map.Add({ControlAction::CameraCycle, BindingContext::Driving, button(6), false, 1.0});
    map.Add({ControlAction::LookBack, BindingContext::Driving, button(7), false, 1.0});
    map.Add({ControlAction::Pause, BindingContext::Any, button(8), false, 1.0});
    map.Add({ControlAction::Restart, BindingContext::Driving, button(9), false, 1.0});
    map.Add({ControlAction::Recover, BindingContext::Driving, button(12), false, 1.0});
    map.Add({ControlAction::GhostToggle, BindingContext::Driving, button(13), false, 1.0});
    map.Add({ControlAction::MenuAccept, BindingContext::Menu, button(10), false, 1.0});
    map.Add({ControlAction::MenuBack, BindingContext::Menu, button(11), false, 1.0});
    map.Add({ControlAction::MenuNext, BindingContext::Menu, button(14), false, 1.0});
    map.Add({ControlAction::MenuPrevious, BindingContext::Menu, button(15), false, 1.0});
    return map;
}

inline BindingMap DefaultWheelBindings() noexcept
{
    BindingMap map;
    const auto axis = [](std::uint16_t code) noexcept {
        return SignalId{
            InputDeviceKind::Wheel,
            InputSignalKind::Axis,
            code,
            0,
        };
    };
    const auto button = [](std::uint16_t code) noexcept {
        return SignalId{
            InputDeviceKind::Wheel,
            InputSignalKind::Button,
            code,
            0,
        };
    };
    map.Add({ControlAction::Steer, BindingContext::Driving, axis(1), false, 1.0});
    map.Add({ControlAction::Throttle, BindingContext::Driving, axis(2), false, 1.0});
    map.Add({ControlAction::Brake, BindingContext::Driving, axis(3), false, 1.0});
    map.Add({ControlAction::Handbrake, BindingContext::Driving, axis(4), false, 1.0});
    map.Add({ControlAction::ShiftUp, BindingContext::Driving, button(5), false, 1.0});
    map.Add({ControlAction::ShiftDown, BindingContext::Driving, button(6), false, 1.0});
    map.Add({ControlAction::Pause, BindingContext::Any, button(7), false, 1.0});
    map.Add({ControlAction::Restart, BindingContext::Driving, button(8), false, 1.0});
    map.Add({ControlAction::Recover, BindingContext::Driving, button(9), false, 1.0});
    map.Add({ControlAction::MenuAccept, BindingContext::Menu, button(10), false, 1.0});
    map.Add({ControlAction::MenuBack, BindingContext::Menu, button(11), false, 1.0});
    return map;
}

inline ControlProfile MakePreset(ControlPresetId id)
{
    ControlProfile profile = DefaultControlProfile();
    const auto description = DescribePreset(id);
    profile.name.assign(description.name);
    profile.revision = 1;

    switch (id)
    {
        case ControlPresetId::KeyboardDefault:
            profile.bindings = DefaultKeyboardBindings();
            profile.preferredDevice = InputDeviceKind::KeyboardMouse;
            break;
        case ControlPresetId::GamepadDefault:
            profile.bindings = DefaultGamepadBindings();
            profile.preferredDevice = InputDeviceKind::Gamepad;
            break;
        case ControlPresetId::GamepadLowMotion:
            profile.bindings = DefaultGamepadBindings();
            profile.preferredDevice = InputDeviceKind::Gamepad;
            profile.motion = PresetMotionComfort(MotionComfortPreset::Reduced);
            profile.readability.reduceFlashing = true;
            break;
        case ControlPresetId::WheelDefault:
            profile.bindings = DefaultWheelBindings();
            profile.preferredDevice = InputDeviceKind::Wheel;
            break;
        case ControlPresetId::HighReadability:
            profile.bindings = DefaultKeyboardBindings();
            profile.preferredDevice = InputDeviceKind::KeyboardMouse;
            profile.readability = HighReadabilityPreset();
            profile.motion = PresetMotionComfort(MotionComfortPreset::Reduced);
            break;
    }
    return profile;
}
} // namespace latebrake::accessibility
