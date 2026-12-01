#pragma once

#include "Controls/ControlAxisCalibration.h"
#include "Controls/ControlBindingProfile.h"
#include <algorithm>
#include <cmath>

namespace latebrake::controls
{
struct WheelProfile final
{
    AxisCalibration Steering{};
    AxisCalibration Throttle{};
    AxisCalibration Brake{};
    AxisCalibration Clutch{};
    CurveParameters SteeringCurve{};
    CurveParameters ThrottleCurve{};
    CurveParameters BrakeCurve{};
    double SteeringDegrees = 900.0;
    double ForceFeedbackScale = 0.75;
    double MinimumForce = 0.0;
    double Damping = 0.15;
    bool SoftLock = true;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Steering.Valid() && Throttle.Valid() && Brake.Valid() && Clutch.Valid() &&
               SteeringCurve.Valid() && ThrottleCurve.Valid() && BrakeCurve.Valid() &&
               Finite(SteeringDegrees) && SteeringDegrees >= 180.0 && SteeringDegrees <= 1440.0 &&
               Finite(ForceFeedbackScale) && ForceFeedbackScale >= 0.0 && ForceFeedbackScale <= 1.0 &&
               Finite(MinimumForce) && MinimumForce >= 0.0 && MinimumForce <= 0.5 &&
               Finite(Damping) && Damping >= 0.0 && Damping <= 1.0;
    }
};

inline WheelProfile DefaultWheelProfile() noexcept
{
    WheelProfile p;
    p.Steering = DefaultCenteredStickCalibration();
    p.Steering.InnerDeadzone = 0.015;
    p.Throttle = DefaultTriggerCalibration();
    p.Brake = DefaultTriggerCalibration();
    p.Clutch = DefaultTriggerCalibration();
    p.SteeringCurve.Kind = CurveKind::Linear;
    p.ThrottleCurve = TriggerCurve(0.25);
    p.BrakeCurve = TriggerCurve(0.15);
    return p;
}

struct WheelDriveInput final
{
    double SteeringRaw = 0.0;
    double ThrottleRaw = 0.0;
    double BrakeRaw = 0.0;
    double ClutchRaw = 0.0;
    bool Focused = true;
};

struct WheelDriveOutput final
{
    double Steering = 0.0;
    double Throttle = 0.0;
    double Brake = 0.0;
    double Clutch = 0.0;
    double SteeringAngleDegrees = 0.0;
    bool Valid = false;
};

inline WheelDriveOutput EvaluateWheelDrive(const WheelDriveInput& input,
                                           const WheelProfile& profile) noexcept
{
    WheelDriveOutput output;
    if (!profile.Valid() || !input.Focused || !Finite(input.SteeringRaw) ||
        !Finite(input.ThrottleRaw) || !Finite(input.BrakeRaw) || !Finite(input.ClutchRaw)) return output;
    const auto steer = EvaluateAxis(input.SteeringRaw, profile.Steering, profile.SteeringCurve);
    const auto throttle = EvaluateAxis(input.ThrottleRaw, profile.Throttle, profile.ThrottleCurve);
    const auto brake = EvaluateAxis(input.BrakeRaw, profile.Brake, profile.BrakeCurve);
    const auto clutch = EvaluateAxis(input.ClutchRaw, profile.Clutch, TriggerCurve(0.0));
    if (!steer.Valid || !throttle.Valid || !brake.Valid || !clutch.Valid) return output;
    output.Steering = ClampSigned(steer.Curved);
    output.Throttle = Clamp01(throttle.Curved);
    output.Brake = Clamp01(brake.Curved);
    output.Clutch = Clamp01(clutch.Curved);
    output.SteeringAngleDegrees = output.Steering * profile.SteeringDegrees * 0.5;
    output.Valid = true;
    return output;
}

} // namespace latebrake::controls
