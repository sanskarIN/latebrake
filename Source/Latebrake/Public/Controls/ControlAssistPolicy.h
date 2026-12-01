#pragma once

#include "Controls/ControlAccessibilityProfile.h"
#include <algorithm>
#include <cmath>

namespace latebrake::controls
{
struct DriverControlIntent final
{
    double Steering = 0.0;
    double Throttle = 0.0;
    double Brake = 0.0;
    double SpeedCmS = 0.0;
    double YawRateRadS = 0.0;
    double LateralSlip = 0.0;
    bool Grounded = true;
    bool RaceGreen = false;
    bool Valid = false;
};

struct AssistEnvelope final
{
    double SteeringCorrectionLimit = 0.20;
    double ThrottleReductionLimit = 0.35;
    double BrakeAdditionLimit = 0.25;
    double MinimumActiveSpeedCmS = 500.0;
    double MaximumActiveSpeedCmS = 10000.0;
    double SlipThreshold = 0.35;
    double YawRateThreshold = 1.4;
    bool NeverIncreaseThrottle = true;
    bool NeverReduceHumanBrake = true;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Finite(SteeringCorrectionLimit) && SteeringCorrectionLimit >= 0.0 && SteeringCorrectionLimit <= 0.5 &&
               Finite(ThrottleReductionLimit) && ThrottleReductionLimit >= 0.0 && ThrottleReductionLimit <= 1.0 &&
               Finite(BrakeAdditionLimit) && BrakeAdditionLimit >= 0.0 && BrakeAdditionLimit <= 0.5 &&
               Finite(MinimumActiveSpeedCmS) && Finite(MaximumActiveSpeedCmS) &&
               MinimumActiveSpeedCmS >= 0.0 && MaximumActiveSpeedCmS > MinimumActiveSpeedCmS &&
               Finite(SlipThreshold) && SlipThreshold > 0.0 && SlipThreshold <= 1.5 &&
               Finite(YawRateThreshold) && YawRateThreshold > 0.0 && YawRateThreshold <= 8.0;
    }
};

struct AssistedControlIntent final
{
    double HumanSteering = 0.0;
    double HumanThrottle = 0.0;
    double HumanBrake = 0.0;
    double Steering = 0.0;
    double Throttle = 0.0;
    double Brake = 0.0;
    double SteeringCorrection = 0.0;
    double ThrottleReduction = 0.0;
    double BrakeAddition = 0.0;
    bool AssistanceActive = false;
    bool HumanBrakePreserved = true;
    bool HumanThrottleNeverIncreased = true;
    bool Valid = false;
};

inline AssistedControlIntent ApplyAccessibilityAssist(
    const DriverControlIntent& intent,
    const AccessibilityOptions& accessibility,
    AssistEnvelope envelope = {}) noexcept
{
    AssistedControlIntent out;
    if (!intent.Valid || !accessibility.Valid() || !envelope.Valid() ||
        !Finite(intent.Steering) || !Finite(intent.Throttle) || !Finite(intent.Brake) ||
        !Finite(intent.SpeedCmS) || !Finite(intent.YawRateRadS) || !Finite(intent.LateralSlip))
        return out;
    out.HumanSteering = ClampSigned(intent.Steering);
    out.HumanThrottle = Clamp01(intent.Throttle);
    out.HumanBrake = Clamp01(intent.Brake);
    out.Steering = out.HumanSteering;
    out.Throttle = out.HumanThrottle;
    out.Brake = out.HumanBrake;
    if (!intent.RaceGreen || !intent.Grounded || intent.SpeedCmS < envelope.MinimumActiveSpeedCmS ||
        intent.SpeedCmS > envelope.MaximumActiveSpeedCmS)
    {
        out.Valid = true;
        return out;
    }

    const double slipSeverity = Clamp01((std::abs(intent.LateralSlip) - envelope.SlipThreshold) /
                                        std::max(envelope.SlipThreshold, ControlEpsilon));
    const double yawSeverity = Clamp01((std::abs(intent.YawRateRadS) - envelope.YawRateThreshold) /
                                       std::max(envelope.YawRateThreshold, ControlEpsilon));
    const double severity = std::max(slipSeverity, yawSeverity);
    if (severity <= ControlEpsilon)
    {
        out.Valid = true;
        return out;
    }

    const double steeringAuthority = accessibility.SteeringAssist * envelope.SteeringCorrectionLimit;
    const double throttleAuthority = accessibility.ThrottleAssist * envelope.ThrottleReductionLimit;
    const double brakeAuthority = accessibility.BrakeAssist * envelope.BrakeAdditionLimit;
    const double desiredSteerCorrection = -std::copysign(steeringAuthority * severity,
                                                          intent.YawRateRadS != 0.0 ? intent.YawRateRadS : intent.LateralSlip);
    out.Steering = ClampSigned(out.HumanSteering + desiredSteerCorrection);
    out.SteeringCorrection = out.Steering - out.HumanSteering;
    out.ThrottleReduction = std::min(out.HumanThrottle, throttleAuthority * severity);
    out.Throttle = Clamp01(out.HumanThrottle - out.ThrottleReduction);
    out.BrakeAddition = std::min(1.0 - out.HumanBrake, brakeAuthority * severity);
    out.Brake = Clamp01(out.HumanBrake + out.BrakeAddition);
    out.AssistanceActive = std::abs(out.SteeringCorrection) > ControlEpsilon ||
                           out.ThrottleReduction > ControlEpsilon || out.BrakeAddition > ControlEpsilon;
    out.HumanBrakePreserved = out.Brake + ControlEpsilon >= out.HumanBrake;
    out.HumanThrottleNeverIncreased = out.Throttle <= out.HumanThrottle + ControlEpsilon;
    out.Valid = out.HumanBrakePreserved && out.HumanThrottleNeverIncreased;
    return out;
}

} // namespace latebrake::controls
