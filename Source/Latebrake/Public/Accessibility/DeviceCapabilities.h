#pragma once

#include "Accessibility/BindingMap.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::accessibility
{
enum class DeviceCapability : std::uint32_t
{
    None = 0,
    Buttons = 1u << 0,
    AnalogSteering = 1u << 1,
    AnalogThrottle = 1u << 2,
    AnalogBrake = 1u << 3,
    Haptics = 1u << 4,
    ForceFeedback = 1u << 5,
    TouchRegions = 1u << 6,
    Pointer = 1u << 7,
};

inline constexpr DeviceCapability operator|(
    DeviceCapability left,
    DeviceCapability right) noexcept
{
    return static_cast<DeviceCapability>(
        static_cast<std::uint32_t>(left) |
        static_cast<std::uint32_t>(right));
}

inline constexpr bool HasCapability(
    DeviceCapability value,
    DeviceCapability required) noexcept
{
    return (static_cast<std::uint32_t>(value) &
            static_cast<std::uint32_t>(required)) ==
           static_cast<std::uint32_t>(required);
}

struct DeviceCapabilityProfile final
{
    InputDeviceKind kind = InputDeviceKind::Unknown;
    DeviceCapability capabilities = DeviceCapability::None;
    std::uint16_t buttonCount = 0;
    std::uint16_t axisCount = 0;
    bool verifiedByRuntime = false;

    bool Valid() const noexcept
    {
        return kind != InputDeviceKind::Unknown &&
               buttonCount <= 128 &&
               axisCount <= 32;
    }
};

inline DeviceCapabilityProfile DefaultCapabilities(
    InputDeviceKind kind) noexcept
{
    switch (kind)
    {
        case InputDeviceKind::KeyboardMouse:
            return {
                kind,
                DeviceCapability::Buttons | DeviceCapability::Pointer,
                104,
                2,
                false,
            };
        case InputDeviceKind::Gamepad:
            return {
                kind,
                DeviceCapability::Buttons |
                DeviceCapability::AnalogSteering |
                DeviceCapability::AnalogThrottle |
                DeviceCapability::AnalogBrake |
                DeviceCapability::Haptics,
                16,
                6,
                false,
            };
        case InputDeviceKind::Touch:
            return {
                kind,
                DeviceCapability::Buttons |
                DeviceCapability::TouchRegions |
                DeviceCapability::Pointer,
                0,
                2,
                false,
            };
        case InputDeviceKind::Wheel:
            return {
                kind,
                DeviceCapability::Buttons |
                DeviceCapability::AnalogSteering |
                DeviceCapability::AnalogThrottle |
                DeviceCapability::AnalogBrake |
                DeviceCapability::Haptics |
                DeviceCapability::ForceFeedback,
                24,
                8,
                false,
            };
        default:
            return {};
    }
}

inline bool DeviceSupportsBinding(
    const DeviceCapabilityProfile& profile,
    const ControlBinding& binding) noexcept
{
    if (!profile.Valid() ||
        !binding.Valid() ||
        profile.kind != binding.signal.device)
    {
        return false;
    }
    if (binding.signal.kind == InputSignalKind::Button ||
        binding.signal.kind == InputSignalKind::Hat)
    {
        return HasCapability(profile.capabilities, DeviceCapability::Buttons);
    }
    if (binding.signal.kind == InputSignalKind::TouchRegion)
    {
        return HasCapability(profile.capabilities, DeviceCapability::TouchRegions);
    }
    if (binding.signal.kind != InputSignalKind::Axis)
    {
        return false;
    }
    switch (binding.action)
    {
        case ControlAction::Steer:
            return HasCapability(profile.capabilities, DeviceCapability::AnalogSteering);
        case ControlAction::Throttle:
            return HasCapability(profile.capabilities, DeviceCapability::AnalogThrottle);
        case ControlAction::Brake:
            return HasCapability(profile.capabilities, DeviceCapability::AnalogBrake);
        default:
            return profile.axisCount > 0;
    }
}

inline std::size_t UnsupportedBindingCount(
    const DeviceCapabilityProfile& profile,
    const BindingMap& bindings) noexcept
{
    std::size_t count = 0;
    for (std::size_t i = 0; i < bindings.Size(); ++i)
    {
        const auto* binding = bindings.At(i);
        if (binding &&
            binding->signal.device == profile.kind &&
            !DeviceSupportsBinding(profile, *binding))
        {
            ++count;
        }
    }
    return count;
}
} // namespace latebrake::accessibility
