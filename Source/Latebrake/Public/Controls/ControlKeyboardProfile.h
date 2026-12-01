#pragma once

#include "Controls/ControlBindingProfile.h"
#include <algorithm>
#include <array>
#include <cstdint>

namespace latebrake::controls
{
struct KeyboardControlPolicy final
{
    double SteeringRampSeconds = 0.16;
    double SteeringReleaseSeconds = 0.12;
    double PedalRampSeconds = 0.08;
    double PedalReleaseSeconds = 0.06;
    bool OpposingSteerCancels = true;
    bool BrakeOverridesThrottle = true;
    bool AllowKeyRepeatForDriving = false;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Finite(SteeringRampSeconds) && SteeringRampSeconds >= 0.0 && SteeringRampSeconds <= 2.0 &&
               Finite(SteeringReleaseSeconds) && SteeringReleaseSeconds >= 0.0 && SteeringReleaseSeconds <= 2.0 &&
               Finite(PedalRampSeconds) && PedalRampSeconds >= 0.0 && PedalRampSeconds <= 2.0 &&
               Finite(PedalReleaseSeconds) && PedalReleaseSeconds >= 0.0 && PedalReleaseSeconds <= 2.0;
    }
};

struct KeyboardDriveState final
{
    bool Left = false;
    bool Right = false;
    bool Throttle = false;
    bool Brake = false;
    double Steering = 0.0;
    double ThrottleValue = 0.0;
    double BrakeValue = 0.0;
    double ClockSeconds = 0.0;
    bool Valid = false;
};

class KeyboardDriveFilter final
{
public:
    [[nodiscard]] bool Configure(KeyboardControlPolicy policy) noexcept
    {
        if (!policy.Valid()) return false;
        Policy_ = policy;
        Reset();
        return true;
    }

    void Reset() noexcept { State_ = {}; LastClock_ = -1.0; }

    [[nodiscard]] KeyboardDriveState Step(bool left, bool right, bool throttle, bool brake,
                                         double clockSeconds) noexcept
    {
        if (!Policy_.Valid() || !Finite(clockSeconds) ||
            (LastClock_ >= 0.0 && clockSeconds < LastClock_)) return {};
        const double dt = LastClock_ < 0.0 ? 0.0 : clockSeconds - LastClock_;
        LastClock_ = clockSeconds;
        const double targetSteer = left == right ? 0.0 : (left ? -1.0 : 1.0);
        const bool effectiveThrottle = throttle && !(Policy_.BrakeOverridesThrottle && brake);
        const double targetThrottle = effectiveThrottle ? 1.0 : 0.0;
        const double targetBrake = brake ? 1.0 : 0.0;
        State_.Steering = Approach(State_.Steering, targetSteer, dt,
            std::abs(targetSteer) > std::abs(State_.Steering) ? Policy_.SteeringRampSeconds : Policy_.SteeringReleaseSeconds);
        State_.ThrottleValue = Approach(State_.ThrottleValue, targetThrottle, dt,
            targetThrottle > State_.ThrottleValue ? Policy_.PedalRampSeconds : Policy_.PedalReleaseSeconds);
        State_.BrakeValue = Approach(State_.BrakeValue, targetBrake, dt,
            targetBrake > State_.BrakeValue ? Policy_.PedalRampSeconds : Policy_.PedalReleaseSeconds);
        State_.Left = left;
        State_.Right = right;
        State_.Throttle = effectiveThrottle;
        State_.Brake = brake;
        State_.ClockSeconds = clockSeconds;
        State_.Valid = Finite(State_.Steering) && Finite(State_.ThrottleValue) && Finite(State_.BrakeValue);
        return State_;
    }

    [[nodiscard]] const KeyboardDriveState& State() const noexcept { return State_; }

private:
    static double Approach(double current, double target, double dt, double duration) noexcept
    {
        if (duration <= ControlEpsilon || dt <= 0.0) return dt <= 0.0 ? current : target;
        const double step = dt / duration;
        if (target > current) return std::min(target, current + step);
        return std::max(target, current - step);
    }

    KeyboardControlPolicy Policy_{};
    KeyboardDriveState State_{};
    double LastClock_ = -1.0;
};

inline bool KeyboardBindingAllowed(const ActionBinding& binding) noexcept
{
    if (!binding.Valid() || binding.Control.Device != DeviceKind::KeyboardMouse) return false;
    if (binding.Control.Kind == BindingKind::MouseAxis)
        return binding.Action == ControlAction::Steer;
    return binding.Control.Kind == BindingKind::Key || binding.Control.Kind == BindingKind::MouseButton;
}

inline bool AuditKeyboardProfile(const ControlBindingProfile& profile) noexcept
{
    bool hasKeyboard = false;
    for (std::size_t i = 0; i < profile.Size(); ++i)
    {
        const auto* binding = profile.At(i);
        if (!binding || !binding->Valid()) return false;
        if (binding->Control.Device == DeviceKind::KeyboardMouse)
        {
            hasKeyboard = true;
            if (!KeyboardBindingAllowed(*binding)) return false;
        }
    }
    return hasKeyboard && profile.Audit().Valid;
}

} // namespace latebrake::controls
