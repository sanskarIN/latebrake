#pragma once

#include "Accessibility/AxisCalibration.h"
#include "Accessibility/BindingMap.h"
#include "Accessibility/ControlTypes.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace latebrake::accessibility
{
constexpr std::uint32_t CurrentControlProfileVersion = 3;

struct DeviceCalibration final
{
    InputDeviceKind device = InputDeviceKind::Unknown;
    AxisCalibration steering{};
    AxisCalibration throttle{};
    AxisCalibration brake{};
    bool hasSteering = false;
    bool hasThrottle = false;
    bool hasBrake = false;

    bool Valid() const noexcept
    {
        if (device == InputDeviceKind::Unknown)
        {
            return false;
        }
        return (!hasSteering || steering.Valid()) &&
               (!hasThrottle || throttle.Valid()) &&
               (!hasBrake || brake.Valid());
    }
};

struct ControlProfile final
{
    std::uint32_t version = CurrentControlProfileVersion;
    std::uint64_t revision = 1;
    std::string name = "Default";
    BindingMap bindings = DefaultKeyboardBindings();
    std::array<DeviceCalibration, 4> calibrations{};
    std::size_t calibrationCount = 0;
    HapticPreferences haptics{};
    ReadabilityPreferences readability{};
    MotionComfortPreferences motion{};
    AssistPreferences assists{};
    InputDeviceKind preferredDevice = InputDeviceKind::KeyboardMouse;

    bool SetName(std::string_view value)
    {
        if (value.empty() || value.size() > MaximumProfileNameBytes)
        {
            return false;
        }
        for (char c : value)
        {
            const auto byte = static_cast<unsigned char>(c);
            if (byte < 0x20 || byte == 0x7f)
            {
                return false;
            }
        }
        name.assign(value);
        TouchRevision();
        return true;
    }

    const DeviceCalibration* Calibration(InputDeviceKind device) const noexcept
    {
        for (std::size_t i = 0; i < calibrationCount; ++i)
        {
            if (calibrations[i].device == device)
            {
                return &calibrations[i];
            }
        }
        return nullptr;
    }

    DeviceCalibration* Calibration(InputDeviceKind device) noexcept
    {
        for (std::size_t i = 0; i < calibrationCount; ++i)
        {
            if (calibrations[i].device == device)
            {
                return &calibrations[i];
            }
        }
        return nullptr;
    }

    bool SetCalibration(const DeviceCalibration& calibration) noexcept
    {
        if (!calibration.Valid())
        {
            return false;
        }
        if (auto* existing = Calibration(calibration.device))
        {
            *existing = calibration;
            TouchRevision();
            return true;
        }
        if (calibrationCount >= calibrations.size())
        {
            return false;
        }
        calibrations[calibrationCount++] = calibration;
        TouchRevision();
        return true;
    }

    bool RemoveCalibration(InputDeviceKind device) noexcept
    {
        for (std::size_t i = 0; i < calibrationCount; ++i)
        {
            if (calibrations[i].device != device)
            {
                continue;
            }
            for (std::size_t j = i + 1; j < calibrationCount; ++j)
            {
                calibrations[j - 1] = calibrations[j];
            }
            --calibrationCount;
            calibrations[calibrationCount] = {};
            TouchRevision();
            return true;
        }
        return false;
    }

    bool AddBinding(const ControlBinding& binding) noexcept
    {
        if (!bindings.Add(binding))
        {
            return false;
        }
        TouchRevision();
        return true;
    }

    bool ReplaceBinding(std::size_t index, const ControlBinding& binding) noexcept
    {
        if (!bindings.Replace(index, binding))
        {
            return false;
        }
        TouchRevision();
        return true;
    }

    bool RemoveBinding(std::size_t index) noexcept
    {
        if (!bindings.Remove(index))
        {
            return false;
        }
        TouchRevision();
        return true;
    }

    void TouchRevision() noexcept
    {
        if (revision != UINT64_MAX)
        {
            ++revision;
        }
    }
};

inline ControlProfile DefaultControlProfile()
{
    ControlProfile profile;
    profile.version = CurrentControlProfileVersion;
    profile.revision = 1;
    profile.name = "Default";
    profile.bindings = DefaultKeyboardBindings();
    profile.preferredDevice = InputDeviceKind::KeyboardMouse;

    DeviceCalibration gamepad;
    gamepad.device = InputDeviceKind::Gamepad;
    gamepad.hasSteering = true;
    gamepad.hasThrottle = true;
    gamepad.hasBrake = true;
    profile.calibrations[profile.calibrationCount++] = gamepad;

    DeviceCalibration wheel;
    wheel.device = InputDeviceKind::Wheel;
    wheel.hasSteering = true;
    wheel.hasThrottle = true;
    wheel.hasBrake = true;
    wheel.steering.innerDeadzone = 0.01;
    wheel.throttle.innerDeadzone = 0.01;
    wheel.brake.innerDeadzone = 0.01;
    profile.calibrations[profile.calibrationCount++] = wheel;
    return profile;
}
} // namespace latebrake::accessibility
