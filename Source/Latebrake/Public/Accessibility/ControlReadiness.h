#pragma once

#include "Accessibility/ControlProfile.h"
#include "Accessibility/DeviceCapabilities.h"
#include "Accessibility/Diagnostics.h"
#include "Accessibility/ProfileValidation.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::accessibility
{
enum class ReadinessCheck : std::uint8_t
{
    ProfileValid,
    DrivingBindings,
    MenuBindings,
    PreferredDeviceKnown,
    PreferredDeviceConnected,
    CalibrationValid,
    DeviceBindingsSupported,
    PresentationValid,
    AssistanceValid,
};

struct ReadinessItem final
{
    ReadinessCheck check = ReadinessCheck::ProfileValid;
    bool passed = false;
    bool required = true;
};

struct ControlReadinessReport final
{
    std::array<ReadinessItem, 9> items{};
    std::size_t count = 0;

    void Add(ReadinessCheck check, bool passed, bool required = true) noexcept
    {
        if (count < items.size())
        {
            items[count++] = {check, passed, required};
        }
    }

    bool Ready() const noexcept
    {
        for (std::size_t i = 0; i < count; ++i)
        {
            if (items[i].required && !items[i].passed)
            {
                return false;
            }
        }
        return true;
    }

    std::size_t FailedRequired() const noexcept
    {
        std::size_t failed = 0;
        for (std::size_t i = 0; i < count; ++i)
        {
            failed += items[i].required && !items[i].passed ? 1u : 0u;
        }
        return failed;
    }
};

inline ControlReadinessReport EvaluateControlReadiness(
    const ControlProfile& profile,
    const InputDeviceTracker& tracker,
    const DeviceCapabilityProfile& preferredCapabilities) noexcept
{
    ControlReadinessReport report;
    const auto validation = ValidateControlProfile(profile);
    report.Add(ReadinessCheck::ProfileValid, validation.Ok());
    report.Add(
        ReadinessCheck::DrivingBindings,
        profile.bindings.HasRequiredDrivingBindings());
    report.Add(
        ReadinessCheck::MenuBindings,
        profile.bindings.HasRequiredMenuBindings(),
        false);
    report.Add(
        ReadinessCheck::PreferredDeviceKnown,
        profile.preferredDevice != InputDeviceKind::Unknown);

    bool connected = false;
    for (std::size_t i = 0; i < MaximumDevices; ++i)
    {
        const auto* slot = tracker.Slot(i);
        if (slot &&
            slot->Active() &&
            slot->kind == profile.preferredDevice)
        {
            connected = true;
            break;
        }
    }
    report.Add(
        ReadinessCheck::PreferredDeviceConnected,
        connected,
        false);

    bool calibrationsValid = true;
    for (std::size_t i = 0; i < profile.calibrationCount; ++i)
    {
        calibrationsValid =
            calibrationsValid && profile.calibrations[i].Valid();
    }
    report.Add(ReadinessCheck::CalibrationValid, calibrationsValid);

    const bool capabilityMatches =
        preferredCapabilities.Valid() &&
        preferredCapabilities.kind == profile.preferredDevice &&
        UnsupportedBindingCount(preferredCapabilities, profile.bindings) == 0;
    report.Add(
        ReadinessCheck::DeviceBindingsSupported,
        capabilityMatches,
        false);

    report.Add(
        ReadinessCheck::PresentationValid,
        profile.haptics.Valid() &&
        profile.readability.Valid() &&
        profile.motion.Valid());
    report.Add(ReadinessCheck::AssistanceValid, profile.assists.Valid());
    return report;
}
} // namespace latebrake::accessibility
