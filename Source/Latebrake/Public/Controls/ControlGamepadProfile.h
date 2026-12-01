#pragma once

#include "Controls/ControlAxisCalibration.h"
#include "Controls/ControlBindingProfile.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
struct GamepadAxisProfile final
{
    AxisCalibration Steering{};
    AxisCalibration Throttle{};
    AxisCalibration Brake{};
    CurveParameters SteeringCurve = SteeringCurveDefault();
    CurveParameters ThrottleCurve = TriggerCurveDefault();
    CurveParameters BrakeCurve = TriggerCurveDefault();

    static CurveParameters SteeringCurveDefault() noexcept
    {
        CurveParameters p;
        p.Kind = CurveKind::Expo;
        p.Expo = 0.65;
        return p;
    }
    static CurveParameters TriggerCurveDefault() noexcept
    {
        CurveParameters p;
        p.Kind = CurveKind::Progressive;
        p.Expo = 0.75;
        return p;
    }

    [[nodiscard]] bool Valid() const noexcept
    {
        return Steering.Valid() && Throttle.Valid() && Brake.Valid() &&
               SteeringCurve.Valid() && ThrottleCurve.Valid() && BrakeCurve.Valid();
    }
};

inline GamepadAxisProfile DefaultGamepadAxes() noexcept
{
    GamepadAxisProfile p;
    p.Steering = DefaultCenteredStickCalibration();
    p.Throttle = DefaultTriggerCalibration();
    p.Brake = DefaultTriggerCalibration();
    return p;
}

struct GamepadDriveInput final
{
    double SteeringRaw = 0.0;
    double ThrottleRaw = 0.0;
    double BrakeRaw = 0.0;
    double ClockSeconds = 0.0;
    bool Focused = true;
};

struct GamepadDriveOutput final
{
    double Steering = 0.0;
    double Throttle = 0.0;
    double Brake = 0.0;
    bool BrakeOverridesThrottle = false;
    bool UsesValidatedCalibration = false;
    bool Valid = false;
};

inline GamepadDriveOutput EvaluateGamepadDrive(const GamepadDriveInput& input,
                                               const GamepadAxisProfile& profile) noexcept
{
    GamepadDriveOutput result;
    if (!profile.Valid() || !Finite(input.SteeringRaw) || !Finite(input.ThrottleRaw) ||
        !Finite(input.BrakeRaw) || !Finite(input.ClockSeconds) || input.ClockSeconds < 0.0 ||
        !input.Focused) return result;
    const auto steer = EvaluateAxis(input.SteeringRaw, profile.Steering, profile.SteeringCurve);
    const auto throttle = EvaluateAxis(input.ThrottleRaw, profile.Throttle, profile.ThrottleCurve);
    const auto brake = EvaluateAxis(input.BrakeRaw, profile.Brake, profile.BrakeCurve);
    if (!steer.Valid || !throttle.Valid || !brake.Valid) return result;
    result.Steering = ClampSigned(steer.Curved);
    result.Throttle = Clamp01(throttle.Curved);
    result.Brake = Clamp01(brake.Curved);
    if (result.Brake > 0.10 && result.Throttle > 0.0)
    {
        result.Throttle *= std::max(0.0, 1.0 - result.Brake * 1.25);
        result.BrakeOverridesThrottle = true;
    }
    result.UsesValidatedCalibration = profile.Steering.Validated &&
        profile.Throttle.Validated && profile.Brake.Validated;
    result.Valid = true;
    return result;
}

struct GamepadProfileAudit final
{
    bool HasSteeringAxis = false;
    bool HasThrottleAxis = false;
    bool HasBrakeAxis = false;
    bool HasMenuNavigation = false;
    bool HasPause = false;
    std::size_t GamepadBindings = 0;
    std::size_t InvalidBindings = 0;
    bool Valid = false;
};

inline GamepadProfileAudit AuditGamepadProfile(const ControlBindingProfile& profile) noexcept
{
    GamepadProfileAudit audit;
    for (std::size_t i = 0; i < profile.Size(); ++i)
    {
        const auto* b = profile.At(i);
        if (!b || !b->Valid()) { ++audit.InvalidBindings; continue; }
        if (b->Control.Device != DeviceKind::Gamepad) continue;
        ++audit.GamepadBindings;
        if (b->Action == ControlAction::Steer && b->Control.IsAxis()) audit.HasSteeringAxis = true;
        if (b->Action == ControlAction::Throttle && b->Control.IsAxis()) audit.HasThrottleAxis = true;
        if (b->Action == ControlAction::Brake && b->Control.IsAxis()) audit.HasBrakeAxis = true;
        if (b->Action == ControlAction::Pause) audit.HasPause = true;
    }
    audit.HasMenuNavigation = profile.CountAction(ControlAction::MenuUp)>0 &&
                              profile.CountAction(ControlAction::MenuDown)>0 &&
                              profile.CountAction(ControlAction::MenuLeft)>0 &&
                              profile.CountAction(ControlAction::MenuRight)>0 &&
                              profile.CountAction(ControlAction::MenuActivate)>0 &&
                              profile.CountAction(ControlAction::MenuBack)>0;
    audit.Valid = audit.GamepadBindings > 0 && audit.InvalidBindings == 0 &&
                  audit.HasSteeringAxis && audit.HasThrottleAxis && audit.HasBrakeAxis &&
                  audit.HasMenuNavigation && audit.HasPause;
    return audit;
}

} // namespace latebrake::controls
