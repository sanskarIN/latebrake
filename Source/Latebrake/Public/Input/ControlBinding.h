#pragma once

#include "Input/InputTypes.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake
{
enum class BindingBehavior : std::uint8_t
{
    Momentary,
    Hold,
    Toggle,
    Analog
};

enum class BindingPolarity : std::int8_t
{
    Negative = -1,
    Full = 0,
    Positive = 1
};

struct ControlBinding final
{
    InputAction Action = InputAction::Steer;
    PhysicalInputControl Control{};
    BindingBehavior Behavior = BindingBehavior::Momentary;
    BindingPolarity Polarity = BindingPolarity::Full;
    double Scale = 1.0;
    bool Enabled = true;

    bool Valid() const noexcept
    {
        if (!Enabled || !ValidInputAction(Action) || !Control.Valid() ||
            !std::isfinite(Scale) || Scale <= 0.0 || Scale > 1.0)
        {
            return false;
        }
        const auto& traits = TraitsFor(Action);
        if (traits.RequiresAxis)
        {
            if (Behavior != BindingBehavior::Analog)
            {
                // Digital keys may still drive an axis by selecting one
                // signed half. A full-range analog binding must be Analog.
                if (Control.Signal != InputSignalKind::Button ||
                    Polarity == BindingPolarity::Full)
                {
                    return false;
                }
            }
            else if (Control.Signal != InputSignalKind::Axis1D)
            {
                return false;
            }
        }
        else
        {
            if (Behavior == BindingBehavior::Analog ||
                Control.Signal != InputSignalKind::Button)
            {
                return false;
            }
            if (Polarity != BindingPolarity::Full)
            {
                return false;
            }
        }
        if (Behavior == BindingBehavior::Toggle && !traits.ToggleAllowed)
        {
            return false;
        }
        if (traits.SafetyCriticalRelease &&
            Behavior == BindingBehavior::Toggle &&
            Action != InputAction::Pause)
        {
            return false;
        }
        return true;
    }

    bool SamePhysicalInput(const ControlBinding& other) const noexcept
    {
        return Control.SameControl(other.Control);
    }

    bool SameLogicalBinding(const ControlBinding& other) const noexcept
    {
        return Action == other.Action &&
               Control.SameControl(other.Control) &&
               Behavior == other.Behavior &&
               Polarity == other.Polarity &&
               Scale == other.Scale &&
               Enabled == other.Enabled;
    }

    double DigitalAxisValue(bool pressed) const noexcept
    {
        if (!pressed || !Valid() || !TraitsFor(Action).RequiresAxis ||
            Control.Signal != InputSignalKind::Button)
        {
            return 0.0;
        }
        if (Polarity == BindingPolarity::Negative)
        {
            return -Scale;
        }
        if (Polarity == BindingPolarity::Positive)
        {
            return Scale;
        }
        return 0.0;
    }
};

inline constexpr std::size_t MaximumControlBindings = 64;

class BindingSet final
{
public:
    std::size_t Size() const noexcept { return Count; }
    bool Empty() const noexcept { return Count == 0; }

    const ControlBinding* At(std::size_t index) const noexcept
    {
        return index < Count ? &Bindings[index] : nullptr;
    }

    ControlBinding* At(std::size_t index) noexcept
    {
        return index < Count ? &Bindings[index] : nullptr;
    }

    void Clear() noexcept
    {
        Bindings = {};
        Count = 0;
        Revision = Revision == std::numeric_limits<std::uint64_t>::max()
            ? Revision : Revision + 1;
    }

    bool Insert(const ControlBinding& binding) noexcept
    {
        if (!binding.Valid() || Count >= Bindings.size())
        {
            return false;
        }
        for (std::size_t i = 0; i < Count; ++i)
        {
            if (Bindings[i].SameLogicalBinding(binding))
            {
                return false;
            }
        }
        Bindings[Count++] = binding;
        BumpRevision();
        return true;
    }

    bool Replace(std::size_t index, const ControlBinding& binding) noexcept
    {
        if (index >= Count || !binding.Valid())
        {
            return false;
        }
        for (std::size_t i = 0; i < Count; ++i)
        {
            if (i != index && Bindings[i].SameLogicalBinding(binding))
            {
                return false;
            }
        }
        Bindings[index] = binding;
        BumpRevision();
        return true;
    }

    bool Erase(std::size_t index) noexcept
    {
        if (index >= Count)
        {
            return false;
        }
        for (std::size_t i = index + 1; i < Count; ++i)
        {
            Bindings[i - 1] = Bindings[i];
        }
        Bindings[--Count] = {};
        BumpRevision();
        return true;
    }

    std::size_t CountAction(InputAction action) const noexcept
    {
        std::size_t matches = 0;
        for (std::size_t i = 0; i < Count; ++i)
        {
            if (Bindings[i].Action == action)
            {
                ++matches;
            }
        }
        return matches;
    }

    const ControlBinding* FindPhysical(
        const PhysicalInputControl& control) const noexcept
    {
        if (!control.Valid())
        {
            return nullptr;
        }
        for (std::size_t i = 0; i < Count; ++i)
        {
            if (Bindings[i].Control.SameControl(control))
            {
                return &Bindings[i];
            }
        }
        return nullptr;
    }

    const ControlBinding* FindAction(
        InputAction action, InputDeviceKind device,
        std::size_t ordinal = 0) const noexcept
    {
        if (!ValidInputAction(action) || !ValidInputDevice(device))
        {
            return nullptr;
        }
        std::size_t seen = 0;
        for (std::size_t i = 0; i < Count; ++i)
        {
            if (Bindings[i].Action == action &&
                Bindings[i].Control.Device == device)
            {
                if (seen == ordinal)
                {
                    return &Bindings[i];
                }
                ++seen;
            }
        }
        return nullptr;
    }

    std::uint64_t EditRevision() const noexcept { return Revision; }

private:
    void BumpRevision() noexcept
    {
        if (Revision != std::numeric_limits<std::uint64_t>::max())
        {
            ++Revision;
        }
    }

    std::array<ControlBinding, MaximumControlBindings> Bindings{};
    std::size_t Count = 0;
    std::uint64_t Revision = 0;
};
} // namespace latebrake
