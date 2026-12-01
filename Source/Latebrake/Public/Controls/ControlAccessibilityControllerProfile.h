#pragma once

#include "Controls/ControlBindingProfile.h"
#include "Controls/ControlDeviceCapability.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
struct AccessibilityControllerPolicy final
{
    double DigitalHoldSeconds = 0.0;
    double AnalogDeadzone = 0.10;
    double AnalogGain = 0.85;
    bool LatchThrottle = false;
    bool LatchBrake = false;
    bool LatchSteering = false;
    bool SequentialMenuMode = false;
    bool ConfirmBeforeDestructiveAction = true;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Finite(DigitalHoldSeconds) && DigitalHoldSeconds >= 0.0 && DigitalHoldSeconds <= 3.0 &&
               Finite(AnalogDeadzone) && AnalogDeadzone >= 0.0 && AnalogDeadzone <= 0.5 &&
               Finite(AnalogGain) && AnalogGain > 0.0 && AnalogGain <= 2.0;
    }
};

struct AccessibilityControllerState final
{
    double Steering = 0.0;
    double Throttle = 0.0;
    double Brake = 0.0;
    bool SteeringLatched = false;
    bool ThrottleLatched = false;
    bool BrakeLatched = false;
    bool Valid = false;
};

class AccessibilityControllerFilter final
{
public:
    [[nodiscard]] bool Configure(AccessibilityControllerPolicy policy) noexcept
    {
        if (!policy.Valid()) return false;
        Policy_ = policy;
        Reset();
        return true;
    }

    void Reset() noexcept { State_ = {}; }

    [[nodiscard]] AccessibilityControllerState Analog(double steer,
                                                      double throttle,
                                                      double brake) noexcept
    {
        if (!Policy_.Valid() || !Finite(steer) || !Finite(throttle) || !Finite(brake)) return {};
        State_.Steering = FilterSigned(steer);
        State_.Throttle = FilterPositive(throttle);
        State_.Brake = FilterPositive(brake);
        State_.Valid = true;
        return State_;
    }

    [[nodiscard]] AccessibilityControllerState Toggle(ControlAction action) noexcept
    {
        if (!Policy_.Valid()) return {};
        switch (action)
        {
        case ControlAction::Steer:
            if (Policy_.LatchSteering) State_.SteeringLatched = !State_.SteeringLatched;
            break;
        case ControlAction::Throttle:
            if (Policy_.LatchThrottle)
            {
                State_.ThrottleLatched = !State_.ThrottleLatched;
                State_.Throttle = State_.ThrottleLatched ? 1.0 : 0.0;
            }
            break;
        case ControlAction::Brake:
            if (Policy_.LatchBrake)
            {
                State_.BrakeLatched = !State_.BrakeLatched;
                State_.Brake = State_.BrakeLatched ? 1.0 : 0.0;
            }
            break;
        default:
            break;
        }
        State_.Valid = true;
        return State_;
    }

    [[nodiscard]] const AccessibilityControllerState& State() const noexcept { return State_; }

private:
    [[nodiscard]] double FilterSigned(double value) const noexcept
    {
        const double v = ClampSigned(value);
        const double magnitude = std::abs(v);
        if (magnitude <= Policy_.AnalogDeadzone) return State_.SteeringLatched ? State_.Steering : 0.0;
        const double normalized = (magnitude - Policy_.AnalogDeadzone) /
                                  std::max(ControlEpsilon, 1.0 - Policy_.AnalogDeadzone);
        return ClampSigned(std::copysign(normalized * Policy_.AnalogGain, v));
    }

    [[nodiscard]] double FilterPositive(double value) const noexcept
    {
        const double v = Clamp01(value);
        if (v <= Policy_.AnalogDeadzone) return 0.0;
        return Clamp01((v - Policy_.AnalogDeadzone) /
                       std::max(ControlEpsilon, 1.0 - Policy_.AnalogDeadzone) * Policy_.AnalogGain);
    }

    AccessibilityControllerPolicy Policy_{};
    AccessibilityControllerState State_{};
};

inline ControlBindingProfile DefaultAccessibilityControllerBindings()
{
    ControlBindingProfile profile;
    ProfileIdentity identity;
    identity.Name = "Accessibility Controller";
    (void)profile.SetIdentity(identity);
    const auto button = [](std::uint16_t code) noexcept
    {
        return PhysicalControl{BindingKind::GamepadButton, code, 0,
                               DeviceKind::AccessibilityController};
    };
    const auto axis = [](std::uint16_t code, std::int8_t direction = 1) noexcept
    {
        return PhysicalControl{BindingKind::GamepadAxis, code, direction,
                               DeviceKind::AccessibilityController};
    };
    (void)profile.Add(Analog(ControlAction::Steer, axis(1), AxisSemantic::Signed));
    (void)profile.Add(Analog(ControlAction::Throttle, axis(2), AxisSemantic::Trigger));
    (void)profile.Add(Analog(ControlAction::Brake, axis(3), AxisSemantic::Trigger));
    (void)profile.Add(Digital(ControlAction::Pause, button(1), true, BindingLayer::Global));
    (void)profile.Add(Digital(ControlAction::Recover, button(2)));
    (void)profile.Add(Digital(ControlAction::MenuUp, button(3), true, BindingLayer::Menu));
    (void)profile.Add(Digital(ControlAction::MenuDown, button(4), true, BindingLayer::Menu));
    (void)profile.Add(Digital(ControlAction::MenuLeft, button(5), true, BindingLayer::Menu));
    (void)profile.Add(Digital(ControlAction::MenuRight, button(6), true, BindingLayer::Menu));
    (void)profile.Add(Digital(ControlAction::MenuActivate, button(7), true, BindingLayer::Menu));
    (void)profile.Add(Digital(ControlAction::MenuBack, button(8), true, BindingLayer::Menu));
    return profile;
}

} // namespace latebrake::controls
