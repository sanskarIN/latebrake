#pragma once

#include "Input/ControlProfileValidation.h"

#include <cstdint>
#include <string_view>

namespace latebrake
{
inline PhysicalInputControl ButtonControl(
    InputDeviceKind device,
    std::uint16_t code,
    std::uint8_t modifiers = 0) noexcept
{
    return {device, InputSignalKind::Button, code, modifiers};
}

inline PhysicalInputControl AxisControl(
    InputDeviceKind device,
    std::uint16_t code) noexcept
{
    return {device, InputSignalKind::Axis1D, code, 0};
}

// The engine adapter supplies stable numeric codes for its actual input map.
// This portable layer defines required semantics without hard-coding Unreal
// FKey names or platform scan codes.
struct DefaultControlLayout final
{
    PhysicalInputControl KeyboardSteerLeft{};
    PhysicalInputControl KeyboardSteerRight{};
    PhysicalInputControl KeyboardThrottle{};
    PhysicalInputControl KeyboardBrake{};
    PhysicalInputControl KeyboardPause{};
    PhysicalInputControl KeyboardMenuNext{};
    PhysicalInputControl KeyboardMenuPrevious{};
    PhysicalInputControl KeyboardMenuConfirm{};
    PhysicalInputControl KeyboardMenuBack{};

    PhysicalInputControl GamepadSteer{};
    PhysicalInputControl GamepadThrottle{};
    PhysicalInputControl GamepadBrake{};
    PhysicalInputControl GamepadPause{};
    PhysicalInputControl GamepadMenuNext{};
    PhysicalInputControl GamepadMenuPrevious{};
    PhysicalInputControl GamepadMenuConfirm{};
    PhysicalInputControl GamepadMenuBack{};

    bool Valid() const noexcept
    {
        const PhysicalInputControl controls[] = {
            KeyboardSteerLeft, KeyboardSteerRight,
            KeyboardThrottle, KeyboardBrake, KeyboardPause,
            KeyboardMenuNext, KeyboardMenuPrevious,
            KeyboardMenuConfirm, KeyboardMenuBack,
            GamepadSteer, GamepadThrottle, GamepadBrake, GamepadPause,
            GamepadMenuNext, GamepadMenuPrevious,
            GamepadMenuConfirm, GamepadMenuBack};
        for (const auto& control : controls)
        {
            if (!control.Valid())
            {
                return false;
            }
        }
        return KeyboardSteerLeft.Device == InputDeviceKind::KeyboardMouse &&
               KeyboardSteerRight.Device == InputDeviceKind::KeyboardMouse &&
               KeyboardThrottle.Device == InputDeviceKind::KeyboardMouse &&
               KeyboardBrake.Device == InputDeviceKind::KeyboardMouse &&
               GamepadSteer.Device == InputDeviceKind::Gamepad &&
               GamepadThrottle.Device == InputDeviceKind::Gamepad &&
               GamepadBrake.Device == InputDeviceKind::Gamepad &&
               GamepadSteer.Signal == InputSignalKind::Axis1D &&
               GamepadThrottle.Signal == InputSignalKind::Axis1D &&
               GamepadBrake.Signal == InputSignalKind::Axis1D;
    }
};

inline bool AddDigitalAxisBinding(
    BindingSet& set,
    InputAction action,
    PhysicalInputControl control,
    BindingPolarity polarity) noexcept
{
    ControlBinding binding;
    binding.Action = action;
    binding.Control = control;
    binding.Behavior = BindingBehavior::Hold;
    binding.Polarity = polarity;
    binding.Scale = 1.0;
    return set.Insert(binding);
}

inline bool AddAnalogBinding(
    BindingSet& set,
    InputAction action,
    PhysicalInputControl control) noexcept
{
    ControlBinding binding;
    binding.Action = action;
    binding.Control = control;
    binding.Behavior = BindingBehavior::Analog;
    binding.Polarity = BindingPolarity::Full;
    binding.Scale = 1.0;
    return set.Insert(binding);
}

inline bool AddButtonBinding(
    BindingSet& set,
    InputAction action,
    PhysicalInputControl control,
    BindingBehavior behavior = BindingBehavior::Momentary) noexcept
{
    ControlBinding binding;
    binding.Action = action;
    binding.Control = control;
    binding.Behavior = behavior;
    binding.Polarity = BindingPolarity::Full;
    binding.Scale = 1.0;
    return set.Insert(binding);
}

inline ControlProfile BuildDefaultControlProfile(
    std::uint64_t profileId,
    std::string_view name,
    const DefaultControlLayout& layout,
    InputDeviceKind preferred = InputDeviceKind::Gamepad) noexcept
{
    if (!layout.Valid() || !ValidInputDevice(preferred))
    {
        return {};
    }

    auto profile = MakeEmptyControlProfile(profileId, name);
    if (!ControlProfileIdentityValid(profile))
    {
        return {};
    }
    profile.PreferredDevice = preferred;

    const bool keyboard =
        AddDigitalAxisBinding(
            profile.Bindings, InputAction::Steer,
            layout.KeyboardSteerLeft, BindingPolarity::Negative) &&
        AddDigitalAxisBinding(
            profile.Bindings, InputAction::Steer,
            layout.KeyboardSteerRight, BindingPolarity::Positive) &&
        AddDigitalAxisBinding(
            profile.Bindings, InputAction::Throttle,
            layout.KeyboardThrottle, BindingPolarity::Positive) &&
        AddDigitalAxisBinding(
            profile.Bindings, InputAction::Brake,
            layout.KeyboardBrake, BindingPolarity::Positive) &&
        AddButtonBinding(
            profile.Bindings, InputAction::Pause,
            layout.KeyboardPause) &&
        AddButtonBinding(
            profile.Bindings, InputAction::MenuNext,
            layout.KeyboardMenuNext, BindingBehavior::Hold) &&
        AddButtonBinding(
            profile.Bindings, InputAction::MenuPrevious,
            layout.KeyboardMenuPrevious, BindingBehavior::Hold) &&
        AddButtonBinding(
            profile.Bindings, InputAction::MenuConfirm,
            layout.KeyboardMenuConfirm) &&
        AddButtonBinding(
            profile.Bindings, InputAction::MenuBack,
            layout.KeyboardMenuBack);

    const bool gamepad =
        AddAnalogBinding(
            profile.Bindings, InputAction::Steer,
            layout.GamepadSteer) &&
        AddAnalogBinding(
            profile.Bindings, InputAction::Throttle,
            layout.GamepadThrottle) &&
        AddAnalogBinding(
            profile.Bindings, InputAction::Brake,
            layout.GamepadBrake) &&
        AddButtonBinding(
            profile.Bindings, InputAction::Pause,
            layout.GamepadPause) &&
        AddButtonBinding(
            profile.Bindings, InputAction::MenuNext,
            layout.GamepadMenuNext, BindingBehavior::Hold) &&
        AddButtonBinding(
            profile.Bindings, InputAction::MenuPrevious,
            layout.GamepadMenuPrevious, BindingBehavior::Hold) &&
        AddButtonBinding(
            profile.Bindings, InputAction::MenuConfirm,
            layout.GamepadMenuConfirm) &&
        AddButtonBinding(
            profile.Bindings, InputAction::MenuBack,
            layout.GamepadMenuBack);

    if (!keyboard || !gamepad ||
        !ValidateControlProfile(profile).Valid())
    {
        return {};
    }
    return profile;
}
} // namespace latebrake
