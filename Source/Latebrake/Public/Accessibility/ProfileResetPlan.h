#pragma once

#include "Accessibility/ControlProfile.h"
#include "Accessibility/ProfileComparison.h"
#include "Accessibility/ProfileValidation.h"

#include <cstdint>

namespace latebrake::accessibility
{
enum class ProfileResetScope : std::uint8_t
{
    Controls,
    Calibration,
    Presentation,
    Assistance,
    All,
};

struct ProfileResetPlan final
{
    ProfileResetScope scope = ProfileResetScope::All;
    ControlProfile proposed{};
    ProfileComparison changes{};
    bool available = false;
    bool requiresConfirmation = false;
};

inline ProfileResetPlan BuildProfileResetPlan(
    const ControlProfile& current,
    ProfileResetScope scope)
{
    ProfileResetPlan plan;
    plan.scope = scope;
    if (!CanActivateProfile(current))
    {
        return plan;
    }

    const ControlProfile defaults = DefaultControlProfile();
    ControlProfile proposed = current;
    switch (scope)
    {
        case ProfileResetScope::Controls:
            proposed.bindings = defaults.bindings;
            proposed.preferredDevice = defaults.preferredDevice;
            break;
        case ProfileResetScope::Calibration:
            proposed.calibrations = defaults.calibrations;
            proposed.calibrationCount = defaults.calibrationCount;
            break;
        case ProfileResetScope::Presentation:
            proposed.haptics = defaults.haptics;
            proposed.readability = defaults.readability;
            proposed.motion = defaults.motion;
            break;
        case ProfileResetScope::Assistance:
            proposed.assists = defaults.assists;
            break;
        case ProfileResetScope::All:
            proposed = defaults;
            proposed.name = current.name;
            break;
    }
    proposed.revision =
        current.revision == UINT64_MAX ? UINT64_MAX : current.revision + 1;
    plan.proposed = proposed;
    plan.changes = CompareProfiles(current, proposed);
    plan.available =
        CanActivateProfile(proposed) &&
        !plan.changes.Equal();
    plan.requiresConfirmation = plan.available;
    return plan;
}

inline bool ApplyProfileResetPlan(
    const ProfileResetPlan& plan,
    bool userConfirmed,
    ControlProfile& output)
{
    if (!userConfirmed ||
        !plan.available ||
        !plan.requiresConfirmation ||
        !CanActivateProfile(plan.proposed))
    {
        return false;
    }
    output = plan.proposed;
    return true;
}
} // namespace latebrake::accessibility
