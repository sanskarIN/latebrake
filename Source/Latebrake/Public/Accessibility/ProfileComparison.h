#pragma once

#include "Accessibility/ControlProfile.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::accessibility
{
enum class ProfileDifferenceKind : std::uint8_t
{
    None,
    Name,
    PreferredDevice,
    BindingAdded,
    BindingRemoved,
    BindingChanged,
    CalibrationAdded,
    CalibrationRemoved,
    CalibrationChanged,
    Haptics,
    Readability,
    MotionComfort,
    Assistance,
};

struct ProfileDifference final
{
    ProfileDifferenceKind kind = ProfileDifferenceKind::None;
    ControlAction action = ControlAction::None;
    InputDeviceKind device = InputDeviceKind::Unknown;
    std::size_t index = 0;
};

struct ProfileComparison final
{
    static constexpr std::size_t Capacity = 128;
    std::array<ProfileDifference, Capacity> differences{};
    std::size_t count = 0;
    bool truncated = false;

    void Add(ProfileDifference difference) noexcept
    {
        if (difference.kind == ProfileDifferenceKind::None)
        {
            return;
        }
        if (count >= differences.size())
        {
            truncated = true;
            return;
        }
        differences[count++] = difference;
    }

    bool Equal() const noexcept { return count == 0 && !truncated; }
};

inline bool EqualAxisCalibration(
    const AxisCalibration& a,
    const AxisCalibration& b) noexcept
{
    return a.physicalMinimum == b.physicalMinimum &&
           a.physicalCenter == b.physicalCenter &&
           a.physicalMaximum == b.physicalMaximum &&
           a.innerDeadzone == b.innerDeadzone &&
           a.outerDeadzone == b.outerDeadzone &&
           a.sensitivity == b.sensitivity &&
           a.exponent == b.exponent &&
           a.inverted == b.inverted;
}

inline bool EqualDeviceCalibration(
    const DeviceCalibration& a,
    const DeviceCalibration& b) noexcept
{
    return a.device == b.device &&
           a.hasSteering == b.hasSteering &&
           a.hasThrottle == b.hasThrottle &&
           a.hasBrake == b.hasBrake &&
           EqualAxisCalibration(a.steering, b.steering) &&
           EqualAxisCalibration(a.throttle, b.throttle) &&
           EqualAxisCalibration(a.brake, b.brake);
}

inline bool EqualBinding(
    const ControlBinding& a,
    const ControlBinding& b) noexcept
{
    return a.action == b.action &&
           a.context == b.context &&
           a.signal == b.signal &&
           a.inverted == b.inverted &&
           a.scale == b.scale;
}

inline ProfileComparison CompareProfiles(
    const ControlProfile& before,
    const ControlProfile& after) noexcept
{
    ProfileComparison result;
    if (before.name != after.name)
    {
        result.Add({ProfileDifferenceKind::Name});
    }
    if (before.preferredDevice != after.preferredDevice)
    {
        result.Add({
            ProfileDifferenceKind::PreferredDevice,
            ControlAction::None,
            after.preferredDevice,
        });
    }

    const std::size_t bindingCommon =
        std::min(before.bindings.Size(), after.bindings.Size());
    for (std::size_t i = 0; i < bindingCommon; ++i)
    {
        const auto* left = before.bindings.At(i);
        const auto* right = after.bindings.At(i);
        if (left && right && !EqualBinding(*left, *right))
        {
            result.Add({
                ProfileDifferenceKind::BindingChanged,
                right->action,
                right->signal.device,
                i,
            });
        }
    }
    for (std::size_t i = bindingCommon; i < before.bindings.Size(); ++i)
    {
        const auto* binding = before.bindings.At(i);
        result.Add({
            ProfileDifferenceKind::BindingRemoved,
            binding ? binding->action : ControlAction::None,
            binding ? binding->signal.device : InputDeviceKind::Unknown,
            i,
        });
    }
    for (std::size_t i = bindingCommon; i < after.bindings.Size(); ++i)
    {
        const auto* binding = after.bindings.At(i);
        result.Add({
            ProfileDifferenceKind::BindingAdded,
            binding ? binding->action : ControlAction::None,
            binding ? binding->signal.device : InputDeviceKind::Unknown,
            i,
        });
    }

    std::array<bool, 4> beforeMatched{};
    for (std::size_t i = 0; i < after.calibrationCount; ++i)
    {
        const auto& right = after.calibrations[i];
        bool found = false;
        for (std::size_t j = 0; j < before.calibrationCount; ++j)
        {
            if (before.calibrations[j].device != right.device)
            {
                continue;
            }
            beforeMatched[j] = true;
            found = true;
            if (!EqualDeviceCalibration(before.calibrations[j], right))
            {
                result.Add({
                    ProfileDifferenceKind::CalibrationChanged,
                    ControlAction::None,
                    right.device,
                    i,
                });
            }
            break;
        }
        if (!found)
        {
            result.Add({
                ProfileDifferenceKind::CalibrationAdded,
                ControlAction::None,
                right.device,
                i,
            });
        }
    }
    for (std::size_t i = 0; i < before.calibrationCount; ++i)
    {
        if (!beforeMatched[i])
        {
            result.Add({
                ProfileDifferenceKind::CalibrationRemoved,
                ControlAction::None,
                before.calibrations[i].device,
                i,
            });
        }
    }

    if (before.haptics.masterStrength != after.haptics.masterStrength ||
        before.haptics.engineStrength != after.haptics.engineStrength ||
        before.haptics.impactStrength != after.haptics.impactStrength ||
        before.haptics.roadStrength != after.haptics.roadStrength ||
        before.haptics.enabled != after.haptics.enabled)
    {
        result.Add({ProfileDifferenceKind::Haptics});
    }
    if (before.readability.textScale != after.readability.textScale ||
        before.readability.hudOpacity != after.readability.hudOpacity ||
        before.readability.contrast != after.readability.contrast ||
        before.readability.highContrastMarkers != after.readability.highContrastMarkers ||
        before.readability.reduceFlashing != after.readability.reduceFlashing ||
        before.readability.colorIndependentSignals != after.readability.colorIndependentSignals)
    {
        result.Add({ProfileDifferenceKind::Readability});
    }
    if (before.motion.preset != after.motion.preset ||
        before.motion.cameraShakeScale != after.motion.cameraShakeScale ||
        before.motion.speedFovScale != after.motion.speedFovScale ||
        before.motion.lookAheadScale != after.motion.lookAheadScale ||
        before.motion.horizonLock != after.motion.horizonLock)
    {
        result.Add({ProfileDifferenceKind::MotionComfort});
    }
    if (before.assists.steering != after.assists.steering ||
        before.assists.throttle != after.assists.throttle ||
        before.assists.braking != after.assists.braking ||
        before.assists.steeringStrength != after.assists.steeringStrength ||
        before.assists.throttleSmoothing != after.assists.throttleSmoothing ||
        before.assists.brakeSupport != after.assists.brakeSupport)
    {
        result.Add({ProfileDifferenceKind::Assistance});
    }
    return result;
}
} // namespace latebrake::accessibility
