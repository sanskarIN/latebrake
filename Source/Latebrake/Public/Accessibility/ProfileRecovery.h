#pragma once

#include "Accessibility/ControlProfile.h"
#include "Accessibility/ProfileComparison.h"
#include "Accessibility/ProfileValidation.h"

namespace latebrake::accessibility
{
enum class RecoveryReason : std::uint8_t
{
    None,
    InvalidProfile,
    UnsupportedVersion,
    MissingRequiredBindings,
    InvalidPreferences,
    InvalidCalibration,
};

struct ProfileRecoveryPlan final
{
    RecoveryReason reason = RecoveryReason::None;
    ControlProfile proposed{};
    ProfileComparison changes{};
    bool requiresUserConfirmation = false;
    bool available = false;
};

inline RecoveryReason DiagnoseRecoveryReason(
    const ControlProfile& profile) noexcept
{
    if (profile.version > CurrentControlProfileVersion)
    {
        return RecoveryReason::UnsupportedVersion;
    }
    const auto report = ValidateControlProfile(profile);
    if (report.Ok())
    {
        return RecoveryReason::None;
    }
    if (report.Contains(ProfileValidationCode::MissingThrottle) ||
        report.Contains(ProfileValidationCode::MissingBrake) ||
        report.Contains(ProfileValidationCode::MissingSteer))
    {
        return RecoveryReason::MissingRequiredBindings;
    }
    if (report.Contains(ProfileValidationCode::InvalidCalibration))
    {
        return RecoveryReason::InvalidCalibration;
    }
    if (report.Contains(ProfileValidationCode::InvalidHaptics) ||
        report.Contains(ProfileValidationCode::InvalidReadability) ||
        report.Contains(ProfileValidationCode::InvalidMotionComfort) ||
        report.Contains(ProfileValidationCode::InvalidAssist))
    {
        return RecoveryReason::InvalidPreferences;
    }
    return RecoveryReason::InvalidProfile;
}

inline ProfileRecoveryPlan BuildRecoveryPlan(
    const ControlProfile& invalid) 
{
    ProfileRecoveryPlan plan;
    plan.reason = DiagnoseRecoveryReason(invalid);
    if (plan.reason == RecoveryReason::None ||
        plan.reason == RecoveryReason::UnsupportedVersion)
    {
        return plan;
    }

    ControlProfile proposed = DefaultControlProfile();
    proposed.name = invalid.name.empty() ? "Recovered" : invalid.name;
    if (!ValidProfileName(proposed.name))
    {
        proposed.name = "Recovered";
    }
    proposed.revision =
        invalid.revision == UINT64_MAX ? UINT64_MAX : invalid.revision + 1;

    if (invalid.readability.Valid())
    {
        proposed.readability = invalid.readability;
    }
    if (invalid.motion.Valid())
    {
        proposed.motion = invalid.motion;
    }
    if (invalid.haptics.Valid())
    {
        proposed.haptics = invalid.haptics;
    }
    if (invalid.assists.Valid())
    {
        proposed.assists = invalid.assists;
    }
    if (invalid.preferredDevice != InputDeviceKind::Unknown)
    {
        proposed.preferredDevice = invalid.preferredDevice;
    }

    plan.proposed = proposed;
    plan.changes = CompareProfiles(invalid, proposed);
    plan.requiresUserConfirmation = true;
    plan.available = CanActivateProfile(proposed);
    return plan;
}

inline bool ApplyRecoveryPlan(
    const ProfileRecoveryPlan& plan,
    bool userConfirmed,
    ControlProfile& output)
{
    if (!userConfirmed ||
        !plan.available ||
        !plan.requiresUserConfirmation ||
        !CanActivateProfile(plan.proposed))
    {
        return false;
    }
    output = plan.proposed;
    return true;
}
} // namespace latebrake::accessibility
