#pragma once

#include "Input/ControlProfile.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake
{
struct ControlIntent final
{
    InputAction Action = InputAction::Steer;
    InputDeviceKind Device = InputDeviceKind::Unknown;
    std::uint64_t Sequence = 0;
    double MonotonicSeconds = 0.0;
    double Value = 0.0;
    bool Pressed = false;
    bool Toggled = false;
    bool RepeatedByPlatform = false;
    bool Valid = false;
};

class ControlEventNormalizer final
{
public:
    void Reset() noexcept
    {
        LastSequence = 0;
        LastSeconds = 0.0;
        ToggleState = {};
        Rejected = 0;
        Accepted = 0;
    }

    ControlIntent Normalize(
        const PortableInputEvent& event,
        const ControlProfile& profile,
        InputContext context) noexcept
    {
        ControlIntent out;
        if (!event.Valid() ||
            event.Sequence <= LastSequence ||
            event.MonotonicSeconds < LastSeconds ||
            !ControlProfileIdentityValid(profile))
        {
            Reject();
            return out;
        }
        LastSequence = event.Sequence;
        LastSeconds = event.MonotonicSeconds;

        const ControlBinding* selected = nullptr;
        for (std::size_t i = 0; i < profile.Bindings.Size(); ++i)
        {
            const auto* binding = profile.Bindings.At(i);
            if (binding == nullptr || !binding->Valid() ||
                !binding->Control.SameControl(event.Control))
            {
                continue;
            }
            if (!ActionAllowedInContext(binding->Action, context))
            {
                continue;
            }
            if (selected != nullptr)
            {
                // A validated profile should never reach ambiguous physical
                // bindings. Fail closed if a caller skipped validation.
                Reject();
                return {};
            }
            selected = binding;
        }

        if (selected == nullptr)
        {
            Reject();
            return out;
        }

        out.Action = selected->Action;
        out.Device = event.Control.Device;
        out.Sequence = event.Sequence;
        out.MonotonicSeconds = event.MonotonicSeconds;
        out.Pressed = event.Pressed;
        out.RepeatedByPlatform = event.RepeatedByPlatform;

        if (TraitsFor(selected->Action).RequiresAxis)
        {
            if (selected->Control.Signal == InputSignalKind::Button)
            {
                out.Value = selected->DigitalAxisValue(event.Pressed);
            }
            else
            {
                const double scaled = event.Value * selected->Scale;
                if (selected->Action == InputAction::Steer)
                {
                    const auto sample =
                        ApplyAxisCalibration(scaled, profile.Steering);
                    if (!sample.Valid)
                    {
                        Reject();
                        return {};
                    }
                    out.Value = sample.Value;
                }
                else if (selected->Action == InputAction::Throttle)
                {
                    const auto sample =
                        ApplyTriggerCalibration(scaled, profile.Throttle);
                    if (!sample.Valid)
                    {
                        Reject();
                        return {};
                    }
                    out.Value = sample.Value;
                }
                else if (selected->Action == InputAction::Brake)
                {
                    const auto sample =
                        ApplyTriggerCalibration(scaled, profile.Brake);
                    if (!sample.Valid)
                    {
                        Reject();
                        return {};
                    }
                    out.Value = sample.Value;
                }
                else
                {
                    Reject();
                    return {};
                }
            }
            out.Pressed = std::abs(out.Value) > 1.0e-9;
        }
        else
        {
            out.Value = event.Pressed ? selected->Scale : 0.0;
            if (selected->Behavior == BindingBehavior::Toggle &&
                event.Pressed && !event.RepeatedByPlatform)
            {
                const auto index =
                    static_cast<std::size_t>(selected->Action);
                if (index >= ToggleState.size())
                {
                    Reject();
                    return {};
                }
                ToggleState[index] = !ToggleState[index];
                out.Toggled = ToggleState[index];
                out.Value = out.Toggled ? selected->Scale : 0.0;
            }
            else if (selected->Behavior == BindingBehavior::Toggle)
            {
                const auto index =
                    static_cast<std::size_t>(selected->Action);
                out.Toggled = index < ToggleState.size() &&
                              ToggleState[index];
                out.Value = out.Toggled ? selected->Scale : 0.0;
            }
        }

        if (!std::isfinite(out.Value) ||
            out.Value < -1.0 || out.Value > 1.0)
        {
            Reject();
            return {};
        }

        out.Valid = true;
        if (Accepted != std::numeric_limits<std::uint64_t>::max())
        {
            ++Accepted;
        }
        return out;
    }

    bool ToggleFor(InputAction action) const noexcept
    {
        const auto index = static_cast<std::size_t>(action);
        return index < ToggleState.size() && ToggleState[index];
    }

    std::uint64_t AcceptedEvents() const noexcept { return Accepted; }
    std::uint64_t RejectedEvents() const noexcept { return Rejected; }

private:
    void Reject() noexcept
    {
        if (Rejected != std::numeric_limits<std::uint64_t>::max())
        {
            ++Rejected;
        }
    }

    std::uint64_t LastSequence = 0;
    double LastSeconds = 0.0;
    std::array<bool, InputActionCount> ToggleState{};
    std::uint64_t Rejected = 0;
    std::uint64_t Accepted = 0;
};
} // namespace latebrake
