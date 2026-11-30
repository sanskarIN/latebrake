#pragma once

#include "Input/ControlBinding.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake
{
enum class BindingConflictKind : std::uint8_t
{
    None,
    InvalidBinding,
    DuplicateLogicalBinding,
    PhysicalCollision,
    ModifierShadow,
    AnalogCollision,
    OpposingDigitalAxisCollision
};

struct BindingConflict final
{
    BindingConflictKind Kind = BindingConflictKind::None;
    std::size_t First = 0;
    std::size_t Second = 0;
    InputAction FirstAction = InputAction::Steer;
    InputAction SecondAction = InputAction::Steer;

    bool Conflict() const noexcept
    {
        return Kind != BindingConflictKind::None;
    }
};

inline bool ModifierSubset(std::uint8_t a, std::uint8_t b) noexcept
{
    return (a & b) == a;
}

inline BindingConflictKind ClassifyBindingConflict(
    const ControlBinding& a, const ControlBinding& b) noexcept
{
    if (!a.Valid() || !b.Valid())
    {
        return BindingConflictKind::InvalidBinding;
    }
    if (a.SameLogicalBinding(b))
    {
        return BindingConflictKind::DuplicateLogicalBinding;
    }
    if (a.Control.Device != b.Control.Device ||
        a.Control.Code != b.Control.Code ||
        a.Control.Signal != b.Control.Signal)
    {
        return BindingConflictKind::None;
    }

    if (a.Control.ModifierMask != b.Control.ModifierMask)
    {
        if (ModifierSubset(a.Control.ModifierMask, b.Control.ModifierMask) ||
            ModifierSubset(b.Control.ModifierMask, a.Control.ModifierMask))
        {
            return BindingConflictKind::ModifierShadow;
        }
        return BindingConflictKind::None;
    }

    if (a.Control.Signal == InputSignalKind::Axis1D &&
        a.Action != b.Action)
    {
        return BindingConflictKind::AnalogCollision;
    }

    if (a.Action == b.Action &&
        TraitsFor(a.Action).RequiresAxis &&
        a.Control.Signal == InputSignalKind::Button &&
        a.Polarity != b.Polarity)
    {
        // The same physical button cannot represent both halves of one axis.
        return BindingConflictKind::OpposingDigitalAxisCollision;
    }

    return BindingConflictKind::PhysicalCollision;
}

inline constexpr std::size_t MaximumBindingConflicts = 128;

struct BindingConflictReport final
{
    std::array<BindingConflict, MaximumBindingConflicts> Items{};
    std::size_t Count = 0;
    std::size_t Dropped = 0;
    std::size_t InvalidBindings = 0;

    const BindingConflict* At(std::size_t index) const noexcept
    {
        return index < Count ? &Items[index] : nullptr;
    }

    bool HasConflicts() const noexcept
    {
        return Count != 0 || Dropped != 0 || InvalidBindings != 0;
    }
};

inline BindingConflictReport DetectBindingConflicts(
    const BindingSet& bindings) noexcept
{
    BindingConflictReport report;
    for (std::size_t i = 0; i < bindings.Size(); ++i)
    {
        const auto* first = bindings.At(i);
        if (first == nullptr || !first->Valid())
        {
            ++report.InvalidBindings;
            continue;
        }
        for (std::size_t j = i + 1; j < bindings.Size(); ++j)
        {
            const auto* second = bindings.At(j);
            if (second == nullptr || !second->Valid())
            {
                continue;
            }
            const auto kind = ClassifyBindingConflict(*first, *second);
            if (kind == BindingConflictKind::None)
            {
                continue;
            }

            BindingConflict conflict;
            conflict.Kind = kind;
            conflict.First = i;
            conflict.Second = j;
            conflict.FirstAction = first->Action;
            conflict.SecondAction = second->Action;
            if (report.Count < report.Items.size())
            {
                report.Items[report.Count++] = conflict;
            }
            else
            {
                ++report.Dropped;
            }
        }
    }
    return report;
}

struct ActionCoverage final
{
    std::array<std::size_t, InputActionCount> Counts{};
    std::size_t MissingDrivingActions = 0;
    std::size_t MissingMenuActions = 0;
};

inline ActionCoverage MeasureActionCoverage(
    const BindingSet& bindings) noexcept
{
    ActionCoverage coverage;
    for (std::size_t i = 0; i < bindings.Size(); ++i)
    {
        const auto* binding = bindings.At(i);
        if (binding != nullptr && binding->Valid())
        {
            const auto index = static_cast<std::size_t>(binding->Action);
            if (index < coverage.Counts.size())
            {
                ++coverage.Counts[index];
            }
        }
    }

    for (const auto& traits : InputActionCatalog)
    {
        const auto index = static_cast<std::size_t>(traits.Action);
        if (traits.RequiredForDriving && coverage.Counts[index] == 0)
        {
            ++coverage.MissingDrivingActions;
        }
        if (traits.RequiredForMenus && coverage.Counts[index] == 0)
        {
            ++coverage.MissingMenuActions;
        }
    }
    return coverage;
}
} // namespace latebrake
