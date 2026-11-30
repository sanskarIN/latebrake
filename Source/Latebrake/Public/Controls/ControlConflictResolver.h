#pragma once

#include "Controls/ControlBindingProfile.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace latebrake::controls
{
inline constexpr std::size_t MaximumConflicts = 64;

enum class ConflictKind : std::uint8_t
{
    None,
    ExactDuplicate,
    SameControlSameLayer,
    GlobalShadow,
    SafetyActionShadow,
    AxisDirectionOverlap,
    PrimaryCollision
};

struct BindingConflictEntry final
{
    std::size_t FirstIndex = 0;
    std::size_t SecondIndex = 0;
    ControlAction FirstAction = ControlAction::None;
    ControlAction SecondAction = ControlAction::None;
    PhysicalControl Control{};
    ConflictKind Kind = ConflictKind::None;
    ConflictSeverity Severity = ConflictSeverity::None;
    bool ResolvableBySwap = false;
    bool ResolvableByDisable = false;
    bool Valid = false;
};

struct ConflictReport final
{
    std::array<BindingConflictEntry, MaximumConflicts> Entries{};
    std::size_t Count = 0;
    std::size_t Blocking = 0;
    std::size_t Recoverable = 0;
    std::size_t Informational = 0;
    bool Truncated = false;
    bool Valid = false;

    [[nodiscard]] const BindingConflictEntry* At(std::size_t index) const noexcept
    {
        return index < Count ? &Entries[index] : nullptr;
    }

    [[nodiscard]] bool HasBlocking() const noexcept { return Blocking > 0; }
};

inline ConflictSeverity SeverityFor(const ActionBinding& first,
                                    const ActionBinding& second,
                                    ConflictKind kind) noexcept
{
    if (kind == ConflictKind::ExactDuplicate) return ConflictSeverity::Recoverable;
    if (ActionIsSafetyCritical(first.Action) || ActionIsSafetyCritical(second.Action))
        return ConflictSeverity::Blocking;
    if (first.Layer == BindingLayer::Global || second.Layer == BindingLayer::Global)
        return ConflictSeverity::Blocking;
    if (!first.ConsumesInput && !second.ConsumesInput)
        return ConflictSeverity::Informational;
    return ConflictSeverity::Recoverable;
}

inline ConflictKind ClassifyConflict(const ActionBinding& first,
                                     const ActionBinding& second) noexcept
{
    if (!first.Valid() || !second.Valid() || !first.Enabled || !second.Enabled)
        return ConflictKind::None;
    if (first.Action == second.Action && first.Control == second.Control)
        return ConflictKind::ExactDuplicate;
    if (!SamePhysicalControl(first, second) || !BindingLayersOverlap(first.Layer, second.Layer))
        return ConflictKind::None;
    if (first.Layer == BindingLayer::Global || second.Layer == BindingLayer::Global)
        return ConflictKind::GlobalShadow;
    if (ActionIsSafetyCritical(first.Action) || ActionIsSafetyCritical(second.Action))
        return ConflictKind::SafetyActionShadow;
    if (first.Control.IsAxis() && second.Control.IsAxis() &&
        first.Control.Code == second.Control.Code && first.Control.Device == second.Control.Device)
        return ConflictKind::AxisDirectionOverlap;
    if (first.Primary && second.Primary) return ConflictKind::PrimaryCollision;
    return ConflictKind::SameControlSameLayer;
}

inline BindingConflictEntry ReviewPair(std::size_t firstIndex,
                                       const ActionBinding& first,
                                       std::size_t secondIndex,
                                       const ActionBinding& second) noexcept
{
    BindingConflictEntry entry;
    const auto kind = ClassifyConflict(first, second);
    if (kind == ConflictKind::None) return entry;
    entry.FirstIndex = firstIndex;
    entry.SecondIndex = secondIndex;
    entry.FirstAction = first.Action;
    entry.SecondAction = second.Action;
    entry.Control = first.Control;
    entry.Kind = kind;
    entry.Severity = SeverityFor(first, second, kind);
    entry.ResolvableBySwap = first.Action != second.Action &&
                             first.Control.Device == second.Control.Device &&
                             kind != ConflictKind::GlobalShadow &&
                             kind != ConflictKind::SafetyActionShadow;
    entry.ResolvableByDisable = !ActionIsSafetyCritical(first.Action) &&
                                !ActionIsSafetyCritical(second.Action);
    entry.Valid = true;
    return entry;
}

inline ConflictReport AnalyzeConflicts(const ControlBindingProfile& profile) noexcept
{
    ConflictReport report;
    for (std::size_t i = 0; i < profile.Size(); ++i)
    {
        const auto* first = profile.At(i);
        if (!first || !first->Valid()) return report;
        for (std::size_t j = i + 1; j < profile.Size(); ++j)
        {
            const auto* second = profile.At(j);
            if (!second || !second->Valid()) return report;
            const auto entry = ReviewPair(i, *first, j, *second);
            if (!entry.Valid) continue;
            if (report.Count >= MaximumConflicts)
            {
                report.Truncated = true;
                continue;
            }
            report.Entries[report.Count++] = entry;
            switch (entry.Severity)
            {
            case ConflictSeverity::Blocking: ++report.Blocking; break;
            case ConflictSeverity::Recoverable: ++report.Recoverable; break;
            case ConflictSeverity::Informational: ++report.Informational; break;
            case ConflictSeverity::None: break;
            }
        }
    }
    report.Valid = true;
    return report;
}

enum class ConflictResolutionMode : std::uint8_t
{
    Reject,
    DisableExisting,
    RemoveExisting,
    SwapControls,
    AllowNonConsuming
};

struct ResolutionPlan final
{
    ConflictResolutionMode Mode = ConflictResolutionMode::Reject;
    std::array<std::size_t, MaximumConflicts> Affected{};
    std::size_t AffectedCount = 0;
    std::size_t BlockingRemaining = 0;
    bool RequiresConfirmation = false;
    bool PreservesRequiredActions = false;
    bool Valid = false;
};

inline bool RequiredAction(ControlAction action) noexcept
{
    return action == ControlAction::Steer || action == ControlAction::Throttle ||
           action == ControlAction::Brake || action == ControlAction::Pause ||
           action == ControlAction::MenuActivate || action == ControlAction::MenuBack;
}

inline ResolutionPlan PlanResolution(const ControlBindingProfile& profile,
                                     const ActionBinding& candidate,
                                     ConflictResolutionMode mode) noexcept
{
    ResolutionPlan plan;
    plan.Mode = mode;
    if (!candidate.Valid()) return plan;
    std::array<bool, MaximumBindings> marked{};
    bool preserves = true;
    for (std::size_t i = 0; i < profile.Size(); ++i)
    {
        const auto* existing = profile.At(i);
        if (!existing || !existing->Valid()) return plan;
        const auto conflict = ReviewPair(i, *existing, profile.Size(), candidate);
        if (!conflict.Valid) continue;
        if (conflict.Severity == ConflictSeverity::Blocking) ++plan.BlockingRemaining;
        if (!marked[i] && plan.AffectedCount < plan.Affected.size())
        {
            marked[i] = true;
            plan.Affected[plan.AffectedCount++] = i;
        }
        if ((mode == ConflictResolutionMode::DisableExisting ||
             mode == ConflictResolutionMode::RemoveExisting) &&
            RequiredAction(existing->Action) && profile.CountAction(existing->Action) <= 1)
            preserves = false;
    }

    plan.RequiresConfirmation = plan.AffectedCount > 0;
    plan.PreservesRequiredActions = preserves;
    switch (mode)
    {
    case ConflictResolutionMode::Reject:
        plan.Valid = plan.AffectedCount == 0;
        break;
    case ConflictResolutionMode::DisableExisting:
    case ConflictResolutionMode::RemoveExisting:
        plan.Valid = preserves && plan.AffectedCount > 0;
        break;
    case ConflictResolutionMode::SwapControls:
        plan.Valid = plan.AffectedCount == 1 && plan.BlockingRemaining == 0;
        break;
    case ConflictResolutionMode::AllowNonConsuming:
        plan.Valid = !candidate.ConsumesInput && plan.BlockingRemaining == 0;
        break;
    }
    return plan;
}

struct ResolutionOutcome final
{
    RebindDisposition Disposition = RebindDisposition::NoChange;
    std::size_t ChangedBindings = 0;
    std::size_t RemainingConflicts = 0;
    bool DrivingReady = false;
    bool MenuReady = false;
    bool Valid = false;
};

inline ResolutionOutcome ApplyCandidate(ControlBindingProfile& profile,
                                        ActionBinding candidate,
                                        ConflictResolutionMode mode) noexcept
{
    ResolutionOutcome outcome;
    if (!candidate.Valid() || ReservedSystemControl(candidate.Control))
    {
        outcome.Disposition = ReservedSystemControl(candidate.Control) ?
            RebindDisposition::RejectedReserved : RebindDisposition::RejectedInvalid;
        return outcome;
    }
    const auto plan = PlanResolution(profile, candidate, mode);
    if (!plan.Valid)
    {
        outcome.Disposition = plan.AffectedCount > 0 ?
            RebindDisposition::RejectedConflict : RebindDisposition::RejectedInvalid;
        return outcome;
    }

    if (mode == ConflictResolutionMode::DisableExisting)
    {
        for (std::size_t i = 0; i < plan.AffectedCount; ++i)
        {
            if (profile.SetEnabled(plan.Affected[i], false)) ++outcome.ChangedBindings;
        }
    }
    else if (mode == ConflictResolutionMode::RemoveExisting)
    {
        // Remove descending so earlier indices are stable.
        for (std::size_t i = plan.AffectedCount; i > 0; --i)
        {
            if (profile.Remove(plan.Affected[i - 1])) ++outcome.ChangedBindings;
        }
    }
    else if (mode == ConflictResolutionMode::SwapControls)
    {
        const auto index = plan.Affected[0];
        auto* existing = profile.At(index);
        if (!existing) return outcome;
        const auto previousCandidate = candidate.Control;
        const auto previousExisting = existing->Control;
        candidate.Control = previousExisting;
        auto replacement = *existing;
        replacement.Control = previousCandidate;
        if (!profile.Replace(index, replacement)) return outcome;
        ++outcome.ChangedBindings;
    }

    if (!profile.Add(candidate)) return outcome;
    ++outcome.ChangedBindings;
    const auto conflicts = AnalyzeConflicts(profile);
    outcome.RemainingConflicts = conflicts.Valid ? conflicts.Blocking + conflicts.Recoverable : 1;
    outcome.DrivingReady = profile.ReadyForDriving();
    outcome.MenuReady = profile.ReadyForMenus();
    outcome.Valid = conflicts.Valid;
    outcome.Disposition = mode == ConflictResolutionMode::SwapControls ?
        RebindDisposition::Swapped :
        (plan.AffectedCount > 0 ? RebindDisposition::Replaced : RebindDisposition::Applied);
    return outcome;
}

} // namespace latebrake::controls
