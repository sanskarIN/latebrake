#pragma once

#include "Input/ControlProfile.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake
{
enum class ControlProfileChangeKind : std::uint8_t
{
    None,
    Name,
    PreferredDevice,
    DeviceSwitchPolicy,
    SteeringCalibration,
    ThrottleCalibration,
    BrakeCalibration,
    Accessibility,
    BindingAdded,
    BindingRemoved,
    BindingChanged
};

struct ControlProfileChange final
{
    ControlProfileChangeKind Kind = ControlProfileChangeKind::None;
    std::size_t Index = 0;
};

inline constexpr std::size_t MaximumControlProfileChanges = 96;

struct ControlProfileDiff final
{
    std::array<ControlProfileChange, MaximumControlProfileChanges> Changes{};
    std::size_t Count = 0;
    std::size_t Dropped = 0;
    bool SameIdentity = false;

    bool Changed() const noexcept
    {
        return Count != 0 || Dropped != 0 || !SameIdentity;
    }
};

inline bool SameAxisCalibration(
    const AxisCalibration& a, const AxisCalibration& b) noexcept
{
    return a.Center == b.Center &&
           a.InnerDeadzone == b.InnerDeadzone &&
           a.OuterDeadzone == b.OuterDeadzone &&
           a.Exponent == b.Exponent &&
           a.Gain == b.Gain &&
           a.Invert == b.Invert;
}

inline bool SameTriggerCalibration(
    const TriggerCalibration& a, const TriggerCalibration& b) noexcept
{
    return a.Rest == b.Rest &&
           a.Full == b.Full &&
           a.Deadzone == b.Deadzone &&
           a.Exponent == b.Exponent &&
           a.Invert == b.Invert;
}

inline bool SameAccessibility(
    const AccessibilityPreferences& a,
    const AccessibilityPreferences& b) noexcept
{
    return a.SchemaVersion == b.SchemaVersion &&
           a.HudScale == b.HudScale &&
           a.TextScale == b.TextScale &&
           a.CameraMotionScale == b.CameraMotionScale &&
           a.VibrationScale == b.VibrationScale &&
           a.MenuHoldSeconds == b.MenuHoldSeconds &&
           a.ColorVision == b.ColorVision &&
           a.Motion == b.Motion &&
           a.HighContrast == b.HighContrast &&
           a.LargeFocusIndicator == b.LargeFocusIndicator &&
           a.PersistentTelemetryLabels == b.PersistentTelemetryLabels &&
           a.HoldInsteadOfRapidTap == b.HoldInsteadOfRapidTap &&
           a.ConfirmDestructiveActions == b.ConfirmDestructiveActions;
}

inline void AddControlProfileChange(
    ControlProfileDiff& diff,
    ControlProfileChangeKind kind,
    std::size_t index = 0) noexcept
{
    if (diff.Count < diff.Changes.size())
    {
        diff.Changes[diff.Count++] = {kind, index};
    }
    else
    {
        ++diff.Dropped;
    }
}

inline ControlProfileDiff DiffControlProfiles(
    const ControlProfile& before,
    const ControlProfile& after) noexcept
{
    ControlProfileDiff diff;
    diff.SameIdentity = SameControlProfileIdentity(before, after);
    if (!diff.SameIdentity)
    {
        return diff;
    }

    if (before.Name() != after.Name())
    {
        AddControlProfileChange(diff, ControlProfileChangeKind::Name);
    }
    if (before.PreferredDevice != after.PreferredDevice)
    {
        AddControlProfileChange(
            diff, ControlProfileChangeKind::PreferredDevice);
    }
    if (before.AutomaticDeviceSwitch != after.AutomaticDeviceSwitch ||
        before.RequireNeutralBeforeDeviceHandoff !=
            after.RequireNeutralBeforeDeviceHandoff ||
        before.AllowPlatformKeyRepeat != after.AllowPlatformKeyRepeat)
    {
        AddControlProfileChange(
            diff, ControlProfileChangeKind::DeviceSwitchPolicy);
    }
    if (!SameAxisCalibration(before.Steering, after.Steering))
    {
        AddControlProfileChange(
            diff, ControlProfileChangeKind::SteeringCalibration);
    }
    if (!SameTriggerCalibration(before.Throttle, after.Throttle))
    {
        AddControlProfileChange(
            diff, ControlProfileChangeKind::ThrottleCalibration);
    }
    if (!SameTriggerCalibration(before.Brake, after.Brake))
    {
        AddControlProfileChange(
            diff, ControlProfileChangeKind::BrakeCalibration);
    }
    if (!SameAccessibility(before.Accessibility, after.Accessibility))
    {
        AddControlProfileChange(
            diff, ControlProfileChangeKind::Accessibility);
    }

    const auto common =
        before.Bindings.Size() < after.Bindings.Size()
            ? before.Bindings.Size() : after.Bindings.Size();
    for (std::size_t i = 0; i < common; ++i)
    {
        const auto* a = before.Bindings.At(i);
        const auto* b = after.Bindings.At(i);
        if (a == nullptr || b == nullptr || !a->SameLogicalBinding(*b))
        {
            AddControlProfileChange(
                diff, ControlProfileChangeKind::BindingChanged, i);
        }
    }
    for (std::size_t i = common; i < before.Bindings.Size(); ++i)
    {
        AddControlProfileChange(
            diff, ControlProfileChangeKind::BindingRemoved, i);
    }
    for (std::size_t i = common; i < after.Bindings.Size(); ++i)
    {
        AddControlProfileChange(
            diff, ControlProfileChangeKind::BindingAdded, i);
    }
    return diff;
}
} // namespace latebrake
