#pragma once

#include "Controls/ControlContextPolicy.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
struct ActionState final
{
    ControlAction Action = ControlAction::None;
    double Value = 0.0;
    double PreviousValue = 0.0;
    double ChangedAtSeconds = 0.0;
    double HeldSeconds = 0.0;
    std::uint64_t Changes = 0;
    DeviceId Source{};
    bool Pressed = false;
    bool Released = false;
    bool Held = false;
    bool Toggled = false;
    bool Valid = false;
};

struct ActionStatePolicy final
{
    double DigitalPressThreshold = 0.5;
    double DigitalReleaseThreshold = 0.25;
    double AnalogNeutralThreshold = 0.02;
    bool TogglePause = false;
    bool ToggleTelemetry = true;
    bool ToggleLookBack = false;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Finite(DigitalPressThreshold) && Finite(DigitalReleaseThreshold) &&
               DigitalPressThreshold > DigitalReleaseThreshold && DigitalPressThreshold <= 1.0 &&
               DigitalReleaseThreshold >= 0.0 && Finite(AnalogNeutralThreshold) &&
               AnalogNeutralThreshold >= 0.0 && AnalogNeutralThreshold <= 0.25;
    }
};

class ActionStateTable final
{
public:
    [[nodiscard]] bool Configure(ActionStatePolicy policy) noexcept
    {
        if (!policy.Valid()) return false;
        Policy_ = policy;
        Reset();
        return true;
    }

    void Reset() noexcept
    {
        States_ = {};
        LastClock_ = 0.0;
        Revision_ = 1;
        for (std::uint8_t raw = 1; raw < static_cast<std::uint8_t>(ControlAction::Count); ++raw)
        {
            auto& state = States_[raw];
            state.Action = static_cast<ControlAction>(raw);
            state.Valid = true;
        }
    }

    [[nodiscard]] bool Apply(const ActionSignal& signal,
                             const ContextPolicy& context) noexcept
    {
        if (!Policy_.Valid() || !signal.Valid || !Finite(signal.Value) ||
            !Finite(signal.ClockSeconds) || signal.ClockSeconds < LastClock_ ||
            !ActionAllowed(signal.Action, context)) return false;
        LastClock_ = signal.ClockSeconds;
        auto& state = States_[static_cast<std::size_t>(signal.Action)];
        state.Pressed = false;
        state.Released = false;
        state.PreviousValue = state.Value;
        const bool digital = !ActionIsAnalog(signal.Action);
        double next = digital ? (signal.Edge == InputEdge::Released ? 0.0 : Clamp01(signal.Value)) :
                                (signal.Action == ControlAction::Steer ? ClampSigned(signal.Value) : Clamp01(signal.Value));
        const bool wasHeld = state.Held;
        const bool nowHeld = digital ?
            (wasHeld ? next > Policy_.DigitalReleaseThreshold : next >= Policy_.DigitalPressThreshold) :
            std::abs(next) > Policy_.AnalogNeutralThreshold;
        if (!wasHeld && nowHeld)
        {
            state.Pressed = true;
            state.ChangedAtSeconds = signal.ClockSeconds;
            ++state.Changes;
            if (ToggleAction(signal.Action)) state.Toggled = !state.Toggled;
        }
        if (wasHeld && !nowHeld)
        {
            state.Released = true;
            state.ChangedAtSeconds = signal.ClockSeconds;
            ++state.Changes;
        }
        state.Held = nowHeld;
        state.Value = ToggleAction(signal.Action) ? (state.Toggled ? 1.0 : 0.0) : next;
        state.Source = signal.Device;
        state.HeldSeconds = state.Held ? signal.ClockSeconds - state.ChangedAtSeconds : 0.0;
        ++Revision_;
        return true;
    }

    void Advance(double clockSeconds) noexcept
    {
        if (!Finite(clockSeconds) || clockSeconds < LastClock_) return;
        LastClock_ = clockSeconds;
        for (std::size_t i = 1; i < States_.size(); ++i)
        {
            auto& state = States_[i];
            state.Pressed = false;
            state.Released = false;
            if (state.Held) state.HeldSeconds = clockSeconds - state.ChangedAtSeconds;
        }
    }

    void ClearDriving() noexcept
    {
        for (std::size_t i = 1; i < States_.size(); ++i)
        {
            auto& state = States_[i];
            if (DefaultLayer(state.Action) != BindingLayer::Driving) continue;
            state.PreviousValue = state.Value;
            state.Value = 0.0;
            state.Held = false;
            state.Pressed = false;
            state.Released = state.PreviousValue != 0.0;
            state.HeldSeconds = 0.0;
            if (state.Released) ++state.Changes;
        }
        ++Revision_;
    }

    [[nodiscard]] const ActionState* Get(ControlAction action) const noexcept
    {
        if (action <= ControlAction::None || action >= ControlAction::Count) return nullptr;
        return &States_[static_cast<std::size_t>(action)];
    }

    [[nodiscard]] double Value(ControlAction action) const noexcept
    {
        const auto* state = Get(action);
        return state ? state->Value : 0.0;
    }

    [[nodiscard]] std::uint64_t Revision() const noexcept { return Revision_; }

private:
    [[nodiscard]] bool ToggleAction(ControlAction action) const noexcept
    {
        if (action == ControlAction::Pause) return Policy_.TogglePause;
        if (action == ControlAction::TelemetryToggle) return Policy_.ToggleTelemetry;
        if (action == ControlAction::LookBack) return Policy_.ToggleLookBack;
        return false;
    }

    ActionStatePolicy Policy_{};
    std::array<ActionState, static_cast<std::size_t>(ControlAction::Count)> States_{};
    double LastClock_ = 0.0;
    std::uint64_t Revision_ = 1;
};

} // namespace latebrake::controls
