#pragma once

#include "Accessibility/ControlTypes.h"

#include <array>
#include <cstddef>
#include <optional>

namespace latebrake::accessibility
{
struct BindingConflict final
{
    BindingConflictKind kind = BindingConflictKind::None;
    std::size_t firstIndex = 0;
    std::size_t secondIndex = 0;
    ControlAction firstAction = ControlAction::None;
    ControlAction secondAction = ControlAction::None;

    constexpr bool HasConflict() const noexcept
    {
        return kind != BindingConflictKind::None;
    }
};

inline constexpr bool IsReservedSignal(const SignalId& signal) noexcept
{
    if (!signal.Valid())
    {
        return false;
    }
    if (signal.device == InputDeviceKind::KeyboardMouse)
    {
        return signal.code == 1 || signal.code == 2;
    }
    if (signal.device == InputDeviceKind::Gamepad)
    {
        return signal.code == 255;
    }
    if (signal.device == InputDeviceKind::Touch)
    {
        return signal.code >= 60000;
    }
    return false;
}

inline BindingConflictKind ConflictBetween(
    const ControlBinding& left,
    const ControlBinding& right) noexcept
{
    if (!left.Valid() || !right.Valid())
    {
        return BindingConflictKind::InvalidSignal;
    }
    if (IsReservedSignal(left.signal) || IsReservedSignal(right.signal))
    {
        return BindingConflictKind::ReservedSignal;
    }
    if (!(left.signal == right.signal) || !ContextsOverlap(left.context, right.context))
    {
        return BindingConflictKind::None;
    }
    if (left.action == right.action &&
        left.context == right.context &&
        left.inverted == right.inverted &&
        left.scale == right.scale)
    {
        return BindingConflictKind::ExactDuplicate;
    }
    if (left.signal.kind == InputSignalKind::Axis &&
        right.signal.kind == InputSignalKind::Axis &&
        left.action != right.action)
    {
        return BindingConflictKind::SameSignalSameContext;
    }
    if (left.signal.kind != right.signal.kind)
    {
        return BindingConflictKind::AxisButtonCollision;
    }
    return BindingConflictKind::SameSignalSameContext;
}

class BindingMap final
{
public:
    std::size_t Size() const noexcept { return count_; }
    bool Empty() const noexcept { return count_ == 0; }

    const ControlBinding* At(std::size_t index) const noexcept
    {
        return index < count_ ? &bindings_[index] : nullptr;
    }

    std::optional<std::size_t> Find(
        ControlAction action,
        InputDeviceKind device,
        BindingContext context = BindingContext::Any) const noexcept
    {
        for (std::size_t i = 0; i < count_; ++i)
        {
            const auto& binding = bindings_[i];
            if (binding.action == action &&
                binding.signal.device == device &&
                (context == BindingContext::Any ||
                 binding.context == BindingContext::Any ||
                 binding.context == context))
            {
                return i;
            }
        }
        return std::nullopt;
    }

    std::size_t CountAction(ControlAction action) const noexcept
    {
        std::size_t count = 0;
        for (std::size_t i = 0; i < count_; ++i)
        {
            count += bindings_[i].action == action ? 1u : 0u;
        }
        return count;
    }

    BindingConflict ValidateCandidate(
        const ControlBinding& candidate,
        std::optional<std::size_t> replacing = std::nullopt) const noexcept
    {
        BindingConflict result;
        if (!candidate.Valid())
        {
            result.kind = BindingConflictKind::InvalidSignal;
            result.firstAction = candidate.action;
            return result;
        }
        if (IsReservedSignal(candidate.signal))
        {
            result.kind = BindingConflictKind::ReservedSignal;
            result.firstAction = candidate.action;
            return result;
        }
        for (std::size_t i = 0; i < count_; ++i)
        {
            if (replacing && i == *replacing)
            {
                continue;
            }
            const auto kind = ConflictBetween(candidate, bindings_[i]);
            if (kind != BindingConflictKind::None)
            {
                result.kind = kind;
                result.firstIndex = replacing.value_or(count_);
                result.secondIndex = i;
                result.firstAction = candidate.action;
                result.secondAction = bindings_[i].action;
                return result;
            }
        }
        return result;
    }

    bool Add(const ControlBinding& binding) noexcept
    {
        if (count_ >= MaximumBindings ||
            ValidateCandidate(binding).HasConflict())
        {
            return false;
        }
        bindings_[count_++] = binding;
        return true;
    }

    bool Replace(std::size_t index, const ControlBinding& binding) noexcept
    {
        if (index >= count_ ||
            ValidateCandidate(binding, index).HasConflict())
        {
            return false;
        }
        bindings_[index] = binding;
        return true;
    }

    bool Remove(std::size_t index) noexcept
    {
        if (index >= count_)
        {
            return false;
        }
        for (std::size_t i = index + 1; i < count_; ++i)
        {
            bindings_[i - 1] = bindings_[i];
        }
        --count_;
        bindings_[count_] = {};
        return true;
    }

    std::size_t RemoveAction(ControlAction action) noexcept
    {
        std::size_t removed = 0;
        std::size_t index = 0;
        while (index < count_)
        {
            if (bindings_[index].action == action)
            {
                Remove(index);
                ++removed;
            }
            else
            {
                ++index;
            }
        }
        return removed;
    }

    void Clear() noexcept
    {
        bindings_ = {};
        count_ = 0;
    }

    BindingConflict FirstConflict() const noexcept
    {
        for (std::size_t i = 0; i < count_; ++i)
        {
            if (!bindings_[i].Valid())
            {
                return {
                    BindingConflictKind::InvalidSignal,
                    i,
                    i,
                    bindings_[i].action,
                    bindings_[i].action,
                };
            }
            if (IsReservedSignal(bindings_[i].signal))
            {
                return {
                    BindingConflictKind::ReservedSignal,
                    i,
                    i,
                    bindings_[i].action,
                    bindings_[i].action,
                };
            }
            for (std::size_t j = i + 1; j < count_; ++j)
            {
                const auto kind = ConflictBetween(bindings_[i], bindings_[j]);
                if (kind != BindingConflictKind::None)
                {
                    return {
                        kind,
                        i,
                        j,
                        bindings_[i].action,
                        bindings_[j].action,
                    };
                }
            }
        }
        return {};
    }

    bool HasRequiredDrivingBindings() const noexcept
    {
        return CountAction(ControlAction::Throttle) > 0 &&
               CountAction(ControlAction::Brake) > 0 &&
               CountAction(ControlAction::Steer) > 0;
    }

    bool HasRequiredMenuBindings() const noexcept
    {
        return CountAction(ControlAction::MenuAccept) > 0 &&
               CountAction(ControlAction::MenuBack) > 0;
    }

    std::array<ControlBinding, MaximumBindings> Snapshot() const noexcept
    {
        return bindings_;
    }

private:
    std::array<ControlBinding, MaximumBindings> bindings_{};
    std::size_t count_ = 0;
};

inline BindingMap DefaultKeyboardBindings() noexcept
{
    BindingMap map;
    const auto key = [](std::uint16_t code) noexcept {
        return SignalId{
            InputDeviceKind::KeyboardMouse,
            InputSignalKind::Button,
            code,
            0,
        };
    };
    map.Add({ControlAction::Throttle, BindingContext::Driving, key(87), false, 1.0});
    map.Add({ControlAction::Brake, BindingContext::Driving, key(83), false, 1.0});
    map.Add({ControlAction::Steer, BindingContext::Driving,
             {InputDeviceKind::KeyboardMouse, InputSignalKind::Axis, 100, 0},
             false, 1.0});
    map.Add({ControlAction::Handbrake, BindingContext::Driving, key(16), false, 1.0});
    map.Add({ControlAction::Nitro, BindingContext::Driving, key(66), false, 1.0});
    map.Add({ControlAction::Pause, BindingContext::Any, key(27), false, 1.0});
    map.Add({ControlAction::Restart, BindingContext::Driving, key(82), false, 1.0});
    map.Add({ControlAction::Recover, BindingContext::Driving, key(84), false, 1.0});
    map.Add({ControlAction::CameraCycle, BindingContext::Driving, key(67), false, 1.0});
    map.Add({ControlAction::LookBack, BindingContext::Driving, key(86), false, 1.0});
    map.Add({ControlAction::GhostToggle, BindingContext::Driving, key(71), false, 1.0});
    map.Add({ControlAction::MenuAccept, BindingContext::Menu, key(13), false, 1.0});
    map.Add({ControlAction::MenuBack, BindingContext::Menu, key(8), false, 1.0});
    map.Add({ControlAction::MenuNext, BindingContext::Menu, key(40), false, 1.0});
    map.Add({ControlAction::MenuPrevious, BindingContext::Menu, key(38), false, 1.0});
    return map;
}
} // namespace latebrake::accessibility
