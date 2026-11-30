#pragma once

#include "Input/ControlBinding.h"

#include <cmath>
#include <cstdint>

namespace latebrake
{
enum class BindingCapturePhase : std::uint8_t
{
    Idle,
    WaitingForNeutral,
    Capturing,
    Captured,
    Cancelled,
    TimedOut
};

struct BindingCaptureConfig final
{
    double ActivityThreshold = 0.25;
    double NeutralThreshold = 0.08;
    double NeutralSeconds = 0.12;
    double TimeoutSeconds = 10.0;

    bool Valid() const noexcept
    {
        return std::isfinite(ActivityThreshold) &&
               ActivityThreshold > NeutralThreshold &&
               ActivityThreshold <= 0.95 &&
               std::isfinite(NeutralThreshold) &&
               NeutralThreshold >= 0.0 && NeutralThreshold <= 0.25 &&
               std::isfinite(NeutralSeconds) &&
               NeutralSeconds >= 0.0 && NeutralSeconds <= 1.0 &&
               std::isfinite(TimeoutSeconds) &&
               TimeoutSeconds >= 1.0 && TimeoutSeconds <= 60.0;
    }
};

struct BindingCaptureReadout final
{
    BindingCapturePhase Phase = BindingCapturePhase::Idle;
    InputAction Action = InputAction::Steer;
    InputDeviceKind Device = InputDeviceKind::Unknown;
    double StartedSeconds = 0.0;
    double DeadlineSeconds = 0.0;
    bool HasBinding = false;
    ControlBinding Binding{};
};

class BindingCaptureSession final
{
public:
    explicit BindingCaptureSession(
        BindingCaptureConfig config = {}) noexcept
        : Config(config.Valid() ? config : BindingCaptureConfig{})
    {
    }

    void Reset() noexcept
    {
        State = {};
        NeutralStarted = 0.0;
        LastSequence = 0;
        RequestedPolarity = BindingPolarity::Full;
        RequestedBehavior = BindingBehavior::Momentary;
    }

    bool Begin(
        InputAction action,
        InputDeviceKind device,
        double nowSeconds,
        BindingPolarity digitalAxisPolarity = BindingPolarity::Full,
        BindingBehavior buttonBehavior = BindingBehavior::Momentary) noexcept
    {
        if (!ValidInputAction(action) || !ValidInputDevice(device) ||
            !std::isfinite(nowSeconds) || nowSeconds < 0.0)
        {
            return false;
        }
        const auto& traits = TraitsFor(action);
        if (!traits.RequiresAxis &&
            buttonBehavior == BindingBehavior::Analog)
        {
            return false;
        }
        if (buttonBehavior == BindingBehavior::Toggle &&
            !traits.ToggleAllowed)
        {
            return false;
        }

        Reset();
        State.Phase = BindingCapturePhase::WaitingForNeutral;
        State.Action = action;
        State.Device = device;
        State.StartedSeconds = nowSeconds;
        State.DeadlineSeconds = nowSeconds + Config.TimeoutSeconds;
        RequestedPolarity = digitalAxisPolarity;
        RequestedBehavior = buttonBehavior;
        return true;
    }

    bool Observe(const PortableInputEvent& event) noexcept
    {
        if (!Active() || !event.Valid() ||
            event.Sequence <= LastSequence ||
            event.Control.Device != State.Device)
        {
            return false;
        }
        LastSequence = event.Sequence;
        if (event.MonotonicSeconds > State.DeadlineSeconds)
        {
            State.Phase = BindingCapturePhase::TimedOut;
            return false;
        }

        if (State.Phase == BindingCapturePhase::WaitingForNeutral)
        {
            if (!Neutral(event))
            {
                NeutralStarted = 0.0;
                return false;
            }
            if (NeutralStarted == 0.0)
            {
                NeutralStarted = event.MonotonicSeconds;
                if (Config.NeutralSeconds > 0.0)
                {
                    return false;
                }
            }
            if (event.MonotonicSeconds - NeutralStarted + 1.0e-9 <
                Config.NeutralSeconds)
            {
                return false;
            }
            State.Phase = BindingCapturePhase::Capturing;
            return false;
        }

        if (State.Phase != BindingCapturePhase::Capturing ||
            !Meaningful(event))
        {
            return false;
        }

        ControlBinding binding;
        binding.Action = State.Action;
        binding.Control = event.Control;
        binding.Scale = 1.0;
        binding.Enabled = true;
        const auto& traits = TraitsFor(State.Action);

        if (traits.RequiresAxis)
        {
            if (event.Control.Signal == InputSignalKind::Axis1D)
            {
                binding.Behavior = BindingBehavior::Analog;
                binding.Polarity = BindingPolarity::Full;
            }
            else
            {
                if (RequestedPolarity == BindingPolarity::Full)
                {
                    return false;
                }
                binding.Behavior = BindingBehavior::Hold;
                binding.Polarity = RequestedPolarity;
            }
        }
        else
        {
            if (event.Control.Signal != InputSignalKind::Button)
            {
                return false;
            }
            binding.Behavior = RequestedBehavior;
            binding.Polarity = BindingPolarity::Full;
        }

        if (!binding.Valid())
        {
            return false;
        }
        State.Binding = binding;
        State.HasBinding = true;
        State.Phase = BindingCapturePhase::Captured;
        return true;
    }

    void Tick(double nowSeconds) noexcept
    {
        if (Active() && std::isfinite(nowSeconds) &&
            nowSeconds > State.DeadlineSeconds)
        {
            State.Phase = BindingCapturePhase::TimedOut;
        }
    }

    void Cancel() noexcept
    {
        if (Active())
        {
            State.Phase = BindingCapturePhase::Cancelled;
            State.HasBinding = false;
            State.Binding = {};
        }
    }

    bool Active() const noexcept
    {
        return State.Phase == BindingCapturePhase::WaitingForNeutral ||
               State.Phase == BindingCapturePhase::Capturing;
    }

    BindingCaptureReadout Readout() const noexcept
    {
        return State;
    }

private:
    bool Neutral(const PortableInputEvent& event) const noexcept
    {
        if (event.Control.Signal == InputSignalKind::Button)
        {
            return !event.Pressed && event.Value == 0.0;
        }
        return std::abs(event.Value) <= Config.NeutralThreshold;
    }

    bool Meaningful(const PortableInputEvent& event) const noexcept
    {
        if (event.RepeatedByPlatform)
        {
            return false;
        }
        if (event.Control.Signal == InputSignalKind::Button)
        {
            return event.Pressed;
        }
        return std::abs(event.Value) >= Config.ActivityThreshold;
    }

    BindingCaptureConfig Config{};
    BindingCaptureReadout State{};
    double NeutralStarted = 0.0;
    std::uint64_t LastSequence = 0;
    BindingPolarity RequestedPolarity = BindingPolarity::Full;
    BindingBehavior RequestedBehavior = BindingBehavior::Momentary;
};
} // namespace latebrake
