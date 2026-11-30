#pragma once

#include "Controls/ControlProfilePersistence.h"
#include "Controls/ControlConflictResolver.h"
#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>

namespace latebrake::controls
{
enum class MigrationFault : std::uint8_t
{
    None,
    UnsupportedSource,
    InvalidSource,
    RequiredActionLost,
    ConflictIntroduced,
    InvalidResult
};

struct MigrationReport final
{
    std::uint32_t FromVersion = 0;
    std::uint32_t ToVersion = 0;
    std::size_t BindingsPreserved = 0;
    std::size_t BindingsAdded = 0;
    std::size_t BindingsRemoved = 0;
    std::size_t DefaultsApplied = 0;
    MigrationFault Fault = MigrationFault::None;
    bool Changed = false;
    bool Valid = false;
};

inline bool HasBinding(const ControlBindingProfile& profile, ControlAction action) noexcept
{
    return profile.CountAction(action) > 0;
}

inline bool AddFallbackBinding(ControlBindingProfile& profile, ControlAction action,
                               PhysicalControl control, BindingLayer layer) noexcept
{
    if (HasBinding(profile, action)) return true;
    return profile.Add(Digital(action, control, true, layer));
}

inline MigrationReport MigrateProfile(PersistedControlProfile& profile,
                                      std::uint32_t targetVersion = CurrentControlProfileVersion) noexcept
{
    MigrationReport report;
    report.FromVersion = profile.Identity.Version;
    report.ToVersion = targetVersion;
    if (targetVersion == 0 || targetVersion > CurrentControlProfileVersion ||
        profile.Identity.Version == 0 || profile.Identity.Version > targetVersion)
    {
        report.Fault = MigrationFault::UnsupportedSource;
        return report;
    }
    if (!profile.Identity.Valid() || !profile.Bindings.Audit().Valid)
    {
        report.Fault = MigrationFault::InvalidSource;
        return report;
    }
    report.BindingsPreserved = profile.Bindings.Size();
    while (profile.Identity.Version < targetVersion)
    {
        if (profile.Identity.Version == 1)
        {
            // v2 formalized menu escape and pause as mandatory fallback controls.
            const auto before = profile.Bindings.Size();
            if (!AddFallbackBinding(profile.Bindings, ControlAction::Pause, Key(80), BindingLayer::Global) ||
                !AddFallbackBinding(profile.Bindings, ControlAction::MenuBack, Key(8), BindingLayer::Menu) ||
                !AddFallbackBinding(profile.Bindings, ControlAction::MenuActivate, Key(13), BindingLayer::Menu))
            {
                report.Fault = MigrationFault::RequiredActionLost;
                return report;
            }
            report.BindingsAdded += profile.Bindings.Size() - before;
            report.DefaultsApplied += 3;
            profile.Accessibility = SanitizeAccessibility(profile.Accessibility);
            ++profile.Identity.Version;
            report.Changed = true;
            continue;
        }
        if (profile.Identity.Version == 2)
        {
            // v3 formalized calibrated gamepad axes and comfort-safe rumble bounds.
            if (!profile.GamepadAxes.Valid())
            {
                profile.GamepadAxes = DefaultGamepadAxes();
                ++report.DefaultsApplied;
            }
            if (!profile.Rumble.Valid())
            {
                profile.Rumble = {};
                ++report.DefaultsApplied;
            }
            profile.Accessibility = SanitizeAccessibility(profile.Accessibility);
            ++profile.Identity.Version;
            report.Changed = true;
            continue;
        }
        report.Fault = MigrationFault::UnsupportedSource;
        return report;
    }
    if (report.Changed)
    {
        ++profile.Identity.Revision;
        ++profile.ContentRevision;
        profile.Imported = true;
    }
    const auto conflicts = AnalyzeConflicts(profile.Bindings);
    if (!conflicts.Valid || conflicts.Blocking > 0)
    {
        report.Fault = MigrationFault::ConflictIntroduced;
        return report;
    }
    if (!HasBinding(profile.Bindings, ControlAction::Brake) ||
        !HasBinding(profile.Bindings, ControlAction::Pause) ||
        !HasBinding(profile.Bindings, ControlAction::MenuBack))
    {
        report.Fault = MigrationFault::RequiredActionLost;
        return report;
    }
    if (!profile.Valid())
    {
        report.Fault = MigrationFault::InvalidResult;
        return report;
    }
    report.Valid = true;
    return report;
}

inline ProfileLoadResult LoadAndMigrateProfile(std::string_view text)
{
    auto load = ParseProfile(text);
    if (!load.Valid) return load;
    if (load.Profile.Identity.Version == CurrentControlProfileVersion) return load;
    const auto report = MigrateProfile(load.Profile);
    if (!report.Valid)
    {
        load.Valid = false;
        load.Fault = ProfileLoadFault::UnsupportedVersion;
        return load;
    }
    load.Migrated = report.Changed;
    return load;
}

} // namespace latebrake::controls
