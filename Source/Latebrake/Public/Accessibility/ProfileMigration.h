#pragma once

#include "Accessibility/ControlProfile.h"
#include "Accessibility/ProfileValidation.h"

#include <cstdint>

namespace latebrake::accessibility
{
enum class MigrationResult : std::uint8_t
{
    NoChange,
    Migrated,
    UnsupportedFutureVersion,
    InvalidSource,
};

inline MigrationResult MigrateControlProfile(ControlProfile& profile)
{
    if (profile.version > CurrentControlProfileVersion)
    {
        return MigrationResult::UnsupportedFutureVersion;
    }
    if (profile.version == 0)
    {
        return MigrationResult::InvalidSource;
    }
    bool changed = false;

    if (profile.version == 1)
    {
        if (profile.bindings.CountAction(ControlAction::MenuAccept) == 0)
        {
            profile.bindings.Add({
                ControlAction::MenuAccept,
                BindingContext::Menu,
                {
                    InputDeviceKind::KeyboardMouse,
                    InputSignalKind::Button,
                    13,
                    0,
                },
                false,
                1.0,
            });
        }
        if (profile.bindings.CountAction(ControlAction::MenuBack) == 0)
        {
            profile.bindings.Add({
                ControlAction::MenuBack,
                BindingContext::Menu,
                {
                    InputDeviceKind::KeyboardMouse,
                    InputSignalKind::Button,
                    8,
                    0,
                },
                false,
                1.0,
            });
        }
        profile.readability = {};
        profile.motion = {};
        profile.version = 2;
        changed = true;
    }

    if (profile.version == 2)
    {
        profile.assists = {};
        if (profile.preferredDevice == InputDeviceKind::Unknown)
        {
            profile.preferredDevice = InputDeviceKind::KeyboardMouse;
        }
        profile.version = 3;
        changed = true;
    }

    if (changed)
    {
        profile.TouchRevision();
    }
    if (!CanActivateProfile(profile))
    {
        return MigrationResult::InvalidSource;
    }
    return changed ? MigrationResult::Migrated : MigrationResult::NoChange;
}
} // namespace latebrake::accessibility
