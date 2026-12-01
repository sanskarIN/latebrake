#pragma once

#include "Input/ControlEventNormalizer.h"
#include "UI/AccessibilityPreferences.h"

#include <cmath>
#include <cstdint>

namespace latebrake
{
// Optional hold-to-confirm admission for destructive menu operations.
// It never executes an action itself; the caller receives a one-frame permit
// after a continuous, focused hold. Driving axes and ordinary navigation are
// intentionally outside this policy.
inline constexpr bool DestructiveMenuAction(InputAction action) noexcept
{
    return action == InputAction::Restart ||
           action == InputAction::GarageBuy;
}

struct AccessibleActionHoldReadout final
{
    InputAction Action = InputAction::Restart;
    double RequiredSeconds = 0.0;
    double HeldSeconds = 0.0;
    bool Tracking = false;
    bool Ready = false;
};

class AccessibleActionHold final
{
public:
    void Reset() noexcept
    {
        State = {};
        StartSeconds = 0.0;
        LastSequence = 0;
    }

    bool Observe(
        const ControlIntent& intent,
        const AccessibilityPreferences& preferences) noexcept
    {
        if (!preferences.Valid() || !intent.Valid ||
            intent.Sequence <= LastSequence ||
            !std::isfinite(intent.MonotonicSeconds) ||
            intent.MonotonicSeconds < 0.0 ||
            !DestructiveMenuAction(intent.Action))
        {
            return false;
        }
        LastSequence = intent.Sequence;

        const double required = preferences.ConfirmDestructiveActions
            ? preferences.MenuHoldSeconds : 0.0;
        if (!intent.Pressed)
        {
            State = {};
            StartSeconds = 0.0;
            return false;
        }

        if (!State.Tracking || State.Action != intent.Action)
        {
            State = {};
            State.Action = intent.Action;
            State.RequiredSeconds = required;
            State.Tracking = true;
            StartSeconds = intent.MonotonicSeconds;
        }

        if (intent.MonotonicSeconds < StartSeconds)
        {
            Reset();
            return false;
        }

        State.HeldSeconds = intent.MonotonicSeconds - StartSeconds;
        State.Ready = State.HeldSeconds + 1.0e-9 >= required;
        return State.Ready;
    }

    void Cancel() noexcept
    {
        State = {};
        StartSeconds = 0.0;
    }

    AccessibleActionHoldReadout Readout() const noexcept
    {
        return State;
    }

private:
    AccessibleActionHoldReadout State{};
    double StartSeconds = 0.0;
    std::uint64_t LastSequence = 0;
};
} // namespace latebrake
