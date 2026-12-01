#pragma once

#include "Accessibility/ControlTypes.h"

#include <algorithm>
#include <cmath>

namespace latebrake::accessibility
{
struct DriverCommand final
{
    double steering = 0.0;
    double throttle = 0.0;
    double brake = 0.0;
    bool handbrake = false;

    bool Finite() const noexcept
    {
        return std::isfinite(steering) &&
               std::isfinite(throttle) &&
               std::isfinite(brake);
    }
};

struct AssistanceObservation final
{
    double recommendedSteering = 0.0;
    double recommendedThrottleCeiling = 1.0;
    double recommendedBrakeFloor = 0.0;
    bool steeringQualified = false;
    bool throttleQualified = false;
    bool brakeQualified = false;
    bool raceActive = false;
    bool playerControl = true;

    bool Valid() const noexcept
    {
        return std::isfinite(recommendedSteering) &&
               recommendedSteering >= -1.0 &&
               recommendedSteering <= 1.0 &&
               std::isfinite(recommendedThrottleCeiling) &&
               recommendedThrottleCeiling >= 0.0 &&
               recommendedThrottleCeiling <= 1.0 &&
               std::isfinite(recommendedBrakeFloor) &&
               recommendedBrakeFloor >= 0.0 &&
               recommendedBrakeFloor <= 1.0;
    }
};

struct AssistanceResult final
{
    DriverCommand command{};
    bool steeringApplied = false;
    bool throttleApplied = false;
    bool brakingApplied = false;
    bool qualified = false;
};

inline double AssistBlend(double modeStrength, AssistMode mode) noexcept
{
    if (!std::isfinite(modeStrength))
    {
        return 0.0;
    }
    const double clamped = std::clamp(modeStrength, 0.0, 1.0);
    switch (mode)
    {
        case AssistMode::Gentle: return std::min(clamped, 0.25);
        case AssistMode::Moderate: return std::min(clamped, 0.5);
        case AssistMode::Off: return 0.0;
    }
    return 0.0;
}

inline AssistanceResult ApplyAssistance(
    const DriverCommand& input,
    const AssistanceObservation& observation,
    const AssistPreferences& preferences) noexcept
{
    AssistanceResult result;
    if (!input.Finite() ||
        !observation.Valid() ||
        !preferences.Valid() ||
        !observation.raceActive ||
        !observation.playerControl)
    {
        return result;
    }
    result.command.steering = std::clamp(input.steering, -1.0, 1.0);
    result.command.throttle = std::clamp(input.throttle, 0.0, 1.0);
    result.command.brake = std::clamp(input.brake, 0.0, 1.0);
    result.command.handbrake = input.handbrake;

    if (observation.steeringQualified && preferences.steering != AssistMode::Off)
    {
        const double blend = AssistBlend(
            preferences.steeringStrength, preferences.steering);
        result.command.steering =
            result.command.steering * (1.0 - blend) +
            observation.recommendedSteering * blend;
        result.command.steering =
            std::clamp(result.command.steering, -1.0, 1.0);
        result.steeringApplied = blend > 0.0;
    }

    if (observation.throttleQualified && preferences.throttle != AssistMode::Off)
    {
        const double blend = AssistBlend(
            preferences.throttleSmoothing, preferences.throttle);
        const double limited = std::min(
            result.command.throttle, observation.recommendedThrottleCeiling);
        result.command.throttle =
            result.command.throttle * (1.0 - blend) + limited * blend;
        result.command.throttle = std::clamp(result.command.throttle, 0.0, 1.0);
        result.throttleApplied =
            blend > 0.0 &&
            limited < input.throttle;
    }

    if (observation.brakeQualified && preferences.braking != AssistMode::Off)
    {
        const double blend = AssistBlend(
            preferences.brakeSupport, preferences.braking);
        const double supported =
            std::max(result.command.brake, observation.recommendedBrakeFloor);
        result.command.brake =
            result.command.brake * (1.0 - blend) + supported * blend;
        result.command.brake = std::clamp(result.command.brake, 0.0, 1.0);
        result.brakingApplied =
            blend > 0.0 &&
            supported > input.brake;
    }

    // Assistance may only reduce throttle or add bounded brake support.
    // It never increases propulsion, releases an explicit player brake,
    // changes handbrake state, or produces steering outside [-1,1].
    if (result.command.throttle > std::clamp(input.throttle, 0.0, 1.0) ||
        result.command.brake < std::clamp(input.brake, 0.0, 1.0) ||
        result.command.handbrake != input.handbrake)
    {
        return {};
    }

    result.qualified = true;
    return result;
}

inline DriverCommand NeutralDriverCommand() noexcept
{
    return {};
}
} // namespace latebrake::accessibility
