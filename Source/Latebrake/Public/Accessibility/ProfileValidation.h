#pragma once

#include "Accessibility/ControlProfile.h"

#include <array>
#include <cstddef>

namespace latebrake::accessibility
{
struct ProfileValidationIssue final
{
    ProfileValidationCode code = ProfileValidationCode::None;
    std::size_t bindingIndex = 0;
    InputDeviceKind device = InputDeviceKind::Unknown;

    constexpr bool Valid() const noexcept
    {
        return code != ProfileValidationCode::None;
    }
};

struct ProfileValidationReport final
{
    static constexpr std::size_t MaximumIssues = 32;
    std::array<ProfileValidationIssue, MaximumIssues> issues{};
    std::size_t count = 0;

    bool Ok() const noexcept { return count == 0; }

    void Add(ProfileValidationIssue issue) noexcept
    {
        if (!issue.Valid() || count >= issues.size())
        {
            return;
        }
        issues[count++] = issue;
    }

    bool Contains(ProfileValidationCode code) const noexcept
    {
        for (std::size_t i = 0; i < count; ++i)
        {
            if (issues[i].code == code)
            {
                return true;
            }
        }
        return false;
    }
};

inline bool ValidProfileName(const std::string& name) noexcept
{
    if (name.empty() || name.size() > MaximumProfileNameBytes)
    {
        return false;
    }
    for (char c : name)
    {
        const auto byte = static_cast<unsigned char>(c);
        if (byte < 0x20 || byte == 0x7f)
        {
            return false;
        }
    }
    return true;
}

inline ProfileValidationReport ValidateControlProfile(
    const ControlProfile& profile) noexcept
{
    ProfileValidationReport report;
    if (profile.version == 0 ||
        profile.version > CurrentControlProfileVersion)
    {
        report.Add({ProfileValidationCode::InvalidVersion});
    }
    if (profile.name.empty())
    {
        report.Add({ProfileValidationCode::EmptyName});
    }
    else if (profile.name.size() > MaximumProfileNameBytes)
    {
        report.Add({ProfileValidationCode::NameTooLong});
    }
    else if (!ValidProfileName(profile.name))
    {
        report.Add({ProfileValidationCode::EmptyName});
    }

    if (profile.bindings.Size() > MaximumBindings)
    {
        report.Add({ProfileValidationCode::TooManyBindings});
    }
    const auto conflict = profile.bindings.FirstConflict();
    if (conflict.HasConflict())
    {
        const auto code =
            conflict.kind == BindingConflictKind::ReservedSignal
            ? ProfileValidationCode::ReservedBinding
            : ProfileValidationCode::DuplicateBinding;
        report.Add({code, conflict.secondIndex});
    }
    if (profile.bindings.CountAction(ControlAction::Throttle) == 0)
    {
        report.Add({ProfileValidationCode::MissingThrottle});
    }
    if (profile.bindings.CountAction(ControlAction::Brake) == 0)
    {
        report.Add({ProfileValidationCode::MissingBrake});
    }
    if (profile.bindings.CountAction(ControlAction::Steer) == 0)
    {
        report.Add({ProfileValidationCode::MissingSteer});
    }
    if (profile.bindings.CountAction(ControlAction::MenuAccept) == 0)
    {
        report.Add({ProfileValidationCode::MissingMenuAccept});
    }

    if (profile.calibrationCount > profile.calibrations.size())
    {
        report.Add({ProfileValidationCode::InvalidCalibration});
    }
    else
    {
        for (std::size_t i = 0; i < profile.calibrationCount; ++i)
        {
            const auto& calibration = profile.calibrations[i];
            if (!calibration.Valid())
            {
                report.Add({
                    ProfileValidationCode::InvalidCalibration,
                    0,
                    calibration.device,
                });
                continue;
            }
            for (std::size_t j = i + 1; j < profile.calibrationCount; ++j)
            {
                if (profile.calibrations[j].device == calibration.device)
                {
                    report.Add({
                        ProfileValidationCode::InvalidCalibration,
                        0,
                        calibration.device,
                    });
                }
            }
        }
    }

    if (!profile.haptics.Valid())
    {
        report.Add({ProfileValidationCode::InvalidHaptics});
    }
    if (!profile.readability.Valid())
    {
        report.Add({ProfileValidationCode::InvalidReadability});
    }
    if (!profile.motion.Valid())
    {
        report.Add({ProfileValidationCode::InvalidMotionComfort});
    }
    if (!profile.assists.Valid())
    {
        report.Add({ProfileValidationCode::InvalidAssist});
    }
    if (profile.preferredDevice == InputDeviceKind::Unknown)
    {
        report.Add({ProfileValidationCode::InvalidCalibration});
    }
    return report;
}

inline bool CanActivateProfile(const ControlProfile& profile) noexcept
{
    return ValidateControlProfile(profile).Ok();
}
} // namespace latebrake::accessibility
