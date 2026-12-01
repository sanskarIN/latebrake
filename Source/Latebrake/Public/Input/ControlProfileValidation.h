#pragma once

#include "Input/BindingConflictDetector.h"
#include "Input/ControlProfile.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake
{
enum class ControlProfileIssue : std::uint8_t
{
    None,
    InvalidIdentity,
    InvalidPreferredDevice,
    InvalidSteeringCalibration,
    InvalidThrottleCalibration,
    InvalidBrakeCalibration,
    InvalidAccessibility,
    InvalidBinding,
    BindingConflict,
    MissingDrivingAction,
    MissingMenuAction,
    TooManyBindings
};

struct ControlProfileValidationPolicy final
{
    bool RequireDrivingCoverage = true;
    bool RequireMenuCoverage = true;
    bool RequireConflictFree = true;
    bool AllowImported = true;
    std::size_t MaximumBindings = MaximumControlBindings;

    bool Valid() const noexcept
    {
        return MaximumBindings > 0 &&
               MaximumBindings <= MaximumControlBindings;
    }
};

struct ControlProfileIssueRecord final
{
    ControlProfileIssue Issue = ControlProfileIssue::None;
    std::size_t BindingIndex = 0;
    std::size_t OtherBindingIndex = 0;
    InputAction Action = InputAction::Steer;
};

inline constexpr std::size_t MaximumControlProfileIssues = 96;

struct ControlProfileValidationReport final
{
    std::array<ControlProfileIssueRecord, MaximumControlProfileIssues> Issues{};
    std::size_t Count = 0;
    std::size_t Dropped = 0;
    std::size_t BindingCount = 0;
    std::size_t ConflictCount = 0;
    std::size_t MissingDrivingActions = 0;
    std::size_t MissingMenuActions = 0;

    bool Valid() const noexcept
    {
        return Count == 0 && Dropped == 0;
    }

    const ControlProfileIssueRecord* At(std::size_t index) const noexcept
    {
        return index < Count ? &Issues[index] : nullptr;
    }
};

inline void AddControlProfileIssue(
    ControlProfileValidationReport& report,
    ControlProfileIssue issue,
    std::size_t bindingIndex = 0,
    std::size_t otherBindingIndex = 0,
    InputAction action = InputAction::Steer) noexcept
{
    ControlProfileIssueRecord record;
    record.Issue = issue;
    record.BindingIndex = bindingIndex;
    record.OtherBindingIndex = otherBindingIndex;
    record.Action = action;
    if (report.Count < report.Issues.size())
    {
        report.Issues[report.Count++] = record;
    }
    else
    {
        ++report.Dropped;
    }
}

inline ControlProfileValidationReport ValidateControlProfile(
    const ControlProfile& profile,
    ControlProfileValidationPolicy policy = {}) noexcept
{
    ControlProfileValidationReport report;
    report.BindingCount = profile.Bindings.Size();

    if (!policy.Valid())
    {
        AddControlProfileIssue(report, ControlProfileIssue::TooManyBindings);
        return report;
    }
    if (!ControlProfileIdentityValid(profile) ||
        (!policy.AllowImported && profile.Imported))
    {
        AddControlProfileIssue(report, ControlProfileIssue::InvalidIdentity);
    }
    if (!ValidInputDevice(profile.PreferredDevice))
    {
        AddControlProfileIssue(
            report, ControlProfileIssue::InvalidPreferredDevice);
    }
    if (!profile.Steering.Valid())
    {
        AddControlProfileIssue(
            report, ControlProfileIssue::InvalidSteeringCalibration);
    }
    if (!profile.Throttle.Valid())
    {
        AddControlProfileIssue(
            report, ControlProfileIssue::InvalidThrottleCalibration);
    }
    if (!profile.Brake.Valid())
    {
        AddControlProfileIssue(
            report, ControlProfileIssue::InvalidBrakeCalibration);
    }
    if (!profile.Accessibility.Valid())
    {
        AddControlProfileIssue(
            report, ControlProfileIssue::InvalidAccessibility);
    }
    if (profile.Bindings.Size() > policy.MaximumBindings)
    {
        AddControlProfileIssue(report, ControlProfileIssue::TooManyBindings);
    }

    for (std::size_t i = 0; i < profile.Bindings.Size(); ++i)
    {
        const auto* binding = profile.Bindings.At(i);
        if (binding == nullptr || !binding->Valid())
        {
            AddControlProfileIssue(
                report, ControlProfileIssue::InvalidBinding, i);
        }
    }

    const auto conflicts = DetectBindingConflicts(profile.Bindings);
    report.ConflictCount =
        conflicts.Count + conflicts.Dropped + conflicts.InvalidBindings;
    if (policy.RequireConflictFree)
    {
        for (std::size_t i = 0; i < conflicts.Count; ++i)
        {
            const auto* conflict = conflicts.At(i);
            if (conflict != nullptr)
            {
                AddControlProfileIssue(
                    report,
                    ControlProfileIssue::BindingConflict,
                    conflict->First,
                    conflict->Second,
                    conflict->FirstAction);
            }
        }
        if (conflicts.Dropped != 0)
        {
            report.Dropped += conflicts.Dropped;
        }
    }

    const auto coverage = MeasureActionCoverage(profile.Bindings);
    report.MissingDrivingActions = coverage.MissingDrivingActions;
    report.MissingMenuActions = coverage.MissingMenuActions;

    if (policy.RequireDrivingCoverage)
    {
        for (const auto& traits : InputActionCatalog)
        {
            const auto index = static_cast<std::size_t>(traits.Action);
            if (traits.RequiredForDriving && coverage.Counts[index] == 0)
            {
                AddControlProfileIssue(
                    report,
                    ControlProfileIssue::MissingDrivingAction,
                    0,
                    0,
                    traits.Action);
            }
        }
    }
    if (policy.RequireMenuCoverage)
    {
        for (const auto& traits : InputActionCatalog)
        {
            const auto index = static_cast<std::size_t>(traits.Action);
            if (traits.RequiredForMenus && coverage.Counts[index] == 0)
            {
                AddControlProfileIssue(
                    report,
                    ControlProfileIssue::MissingMenuAction,
                    0,
                    0,
                    traits.Action);
            }
        }
    }
    return report;
}
} // namespace latebrake
