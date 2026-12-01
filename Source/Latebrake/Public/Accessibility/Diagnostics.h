#pragma once

#include "Accessibility/ControlProfile.h"
#include "Accessibility/DeviceTracker.h"
#include "Accessibility/ProfileValidation.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace latebrake::accessibility
{
enum class DiagnosticCode : std::uint16_t
{
    None,
    ProfileInvalid,
    ProfileVersionOld,
    MissingDrivingBinding,
    MissingMenuBinding,
    BindingConflict,
    CalibrationMissing,
    CalibrationInvalid,
    PreferredDeviceUnavailable,
    MultipleDevicesConnected,
    HapticsDisabled,
    ReducedMotionEnabled,
    FlashReductionEnabled,
    AssistanceEnabled,
};

struct DiagnosticEntry final
{
    DiagnosticSeverity severity = DiagnosticSeverity::Info;
    DiagnosticCode code = DiagnosticCode::None;
    InputDeviceKind device = InputDeviceKind::Unknown;
    ControlAction action = ControlAction::None;

    bool Valid() const noexcept
    {
        return code != DiagnosticCode::None;
    }
};

struct DiagnosticReport final
{
    std::array<DiagnosticEntry, MaximumDiagnosticEntries> entries{};
    std::size_t count = 0;

    void Add(DiagnosticEntry entry) noexcept
    {
        if (!entry.Valid() || count >= entries.size())
        {
            return;
        }
        entries[count++] = entry;
    }

    std::size_t CountSeverity(DiagnosticSeverity severity) const noexcept
    {
        std::size_t result = 0;
        for (std::size_t i = 0; i < count; ++i)
        {
            result += entries[i].severity == severity ? 1u : 0u;
        }
        return result;
    }

    bool HasErrors() const noexcept
    {
        return CountSeverity(DiagnosticSeverity::Error) > 0;
    }
};

inline DiagnosticReport DiagnoseProfile(
    const ControlProfile& profile,
    const InputDeviceTracker* devices = nullptr) noexcept
{
    DiagnosticReport report;
    const auto validation = ValidateControlProfile(profile);
    if (!validation.Ok())
    {
        report.Add({
            DiagnosticSeverity::Error,
            DiagnosticCode::ProfileInvalid,
        });
    }
    if (profile.version < CurrentControlProfileVersion)
    {
        report.Add({
            DiagnosticSeverity::Warning,
            DiagnosticCode::ProfileVersionOld,
        });
    }
    if (!profile.bindings.HasRequiredDrivingBindings())
    {
        report.Add({
            DiagnosticSeverity::Error,
            DiagnosticCode::MissingDrivingBinding,
        });
    }
    if (!profile.bindings.HasRequiredMenuBindings())
    {
        report.Add({
            DiagnosticSeverity::Warning,
            DiagnosticCode::MissingMenuBinding,
        });
    }
    if (profile.bindings.FirstConflict().HasConflict())
    {
        report.Add({
            DiagnosticSeverity::Error,
            DiagnosticCode::BindingConflict,
        });
    }
    for (std::size_t i = 0; i < profile.calibrationCount; ++i)
    {
        const auto& calibration = profile.calibrations[i];
        if (!calibration.Valid())
        {
            report.Add({
                DiagnosticSeverity::Error,
                DiagnosticCode::CalibrationInvalid,
                calibration.device,
            });
        }
    }
    if (profile.preferredDevice == InputDeviceKind::Gamepad ||
        profile.preferredDevice == InputDeviceKind::Wheel)
    {
        if (!profile.Calibration(profile.preferredDevice))
        {
            report.Add({
                DiagnosticSeverity::Warning,
                DiagnosticCode::CalibrationMissing,
                profile.preferredDevice,
            });
        }
    }

    if (!profile.haptics.enabled)
    {
        report.Add({
            DiagnosticSeverity::Info,
            DiagnosticCode::HapticsDisabled,
        });
    }
    if (profile.motion.preset != MotionComfortPreset::Full)
    {
        report.Add({
            DiagnosticSeverity::Info,
            DiagnosticCode::ReducedMotionEnabled,
        });
    }
    if (profile.readability.reduceFlashing)
    {
        report.Add({
            DiagnosticSeverity::Info,
            DiagnosticCode::FlashReductionEnabled,
        });
    }
    if (profile.assists.steering != AssistMode::Off ||
        profile.assists.throttle != AssistMode::Off ||
        profile.assists.braking != AssistMode::Off)
    {
        report.Add({
            DiagnosticSeverity::Info,
            DiagnosticCode::AssistanceEnabled,
        });
    }

    if (devices)
    {
        if (devices->ConnectedCount() > 1)
        {
            report.Add({
                DiagnosticSeverity::Info,
                DiagnosticCode::MultipleDevicesConnected,
            });
        }
        bool preferredAvailable = false;
        for (std::size_t i = 0; i < MaximumDevices; ++i)
        {
            const auto* slot = devices->Slot(i);
            if (slot &&
                slot->Active() &&
                slot->kind == profile.preferredDevice)
            {
                preferredAvailable = true;
                break;
            }
        }
        if (devices->ConnectedCount() > 0 && !preferredAvailable)
        {
            report.Add({
                DiagnosticSeverity::Warning,
                DiagnosticCode::PreferredDeviceUnavailable,
                profile.preferredDevice,
            });
        }
    }
    return report;
}

inline std::string_view DiagnosticCodeName(DiagnosticCode code) noexcept
{
    switch (code)
    {
        case DiagnosticCode::ProfileInvalid: return "ProfileInvalid";
        case DiagnosticCode::ProfileVersionOld: return "ProfileVersionOld";
        case DiagnosticCode::MissingDrivingBinding: return "MissingDrivingBinding";
        case DiagnosticCode::MissingMenuBinding: return "MissingMenuBinding";
        case DiagnosticCode::BindingConflict: return "BindingConflict";
        case DiagnosticCode::CalibrationMissing: return "CalibrationMissing";
        case DiagnosticCode::CalibrationInvalid: return "CalibrationInvalid";
        case DiagnosticCode::PreferredDeviceUnavailable: return "PreferredDeviceUnavailable";
        case DiagnosticCode::MultipleDevicesConnected: return "MultipleDevicesConnected";
        case DiagnosticCode::HapticsDisabled: return "HapticsDisabled";
        case DiagnosticCode::ReducedMotionEnabled: return "ReducedMotionEnabled";
        case DiagnosticCode::FlashReductionEnabled: return "FlashReductionEnabled";
        case DiagnosticCode::AssistanceEnabled: return "AssistanceEnabled";
        default: return "None";
    }
}
} // namespace latebrake::accessibility
