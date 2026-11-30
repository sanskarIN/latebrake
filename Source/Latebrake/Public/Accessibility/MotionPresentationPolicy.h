#pragma once

#include "Accessibility/AccessibilityPreferences.h"

#include <algorithm>
#include <cmath>

namespace latebrake::accessibility
{
struct CameraPresentationDemand final
{
    double requestedShake = 0.0;
    double requestedFovDeltaDegrees = 0.0;
    double requestedLookAheadDegrees = 0.0;
    double requestedRollDegrees = 0.0;
    bool abruptCutRequested = false;

    bool Valid() const noexcept
    {
        return std::isfinite(requestedShake) &&
               requestedShake >= 0.0 && requestedShake <= 1.0 &&
               std::isfinite(requestedFovDeltaDegrees) &&
               std::abs(requestedFovDeltaDegrees) <= 35.0 &&
               std::isfinite(requestedLookAheadDegrees) &&
               std::abs(requestedLookAheadDegrees) <= 90.0 &&
               std::isfinite(requestedRollDegrees) &&
               std::abs(requestedRollDegrees) <= 45.0;
    }
};

struct CameraPresentationOutput final
{
    double shake = 0.0;
    double fovDeltaDegrees = 0.0;
    double lookAheadDegrees = 0.0;
    double rollDegrees = 0.0;
    bool abruptCutAllowed = false;
    bool horizonLocked = false;
    bool valid = false;
};

inline CameraPresentationOutput ApplyMotionComfort(
    const MotionComfortPreferences& preferences,
    const CameraPresentationDemand& demand) noexcept
{
    CameraPresentationOutput out;
    const auto comfort = ResolveMotionComfort(preferences);
    if (!comfort.valid || !demand.Valid())
    {
        return out;
    }
    out.shake =
        std::clamp(demand.requestedShake * comfort.cameraShakeScale,
                   0.0, 1.0);
    out.fovDeltaDegrees =
        demand.requestedFovDeltaDegrees * comfort.speedFovScale;
    out.lookAheadDegrees =
        demand.requestedLookAheadDegrees * comfort.lookAheadScale;
    out.horizonLocked = comfort.horizonLock;
    out.rollDegrees = comfort.horizonLock
        ? 0.0
        : demand.requestedRollDegrees *
          std::max(0.0, comfort.cameraShakeScale);
    out.abruptCutAllowed =
        demand.abruptCutRequested &&
        preferences.preset == MotionComfortPreset::Full;
    if (preferences.preset == MotionComfortPreset::Minimal)
    {
        out.shake = 0.0;
        out.fovDeltaDegrees = 0.0;
        out.rollDegrees = 0.0;
        out.abruptCutAllowed = false;
    }
    out.valid = true;
    return out;
}

inline double LimitCameraTransitionRate(
    double previousValue,
    double requestedValue,
    double deltaSeconds,
    double maximumUnitsPerSecond) noexcept
{
    if (!std::isfinite(previousValue) ||
        !std::isfinite(requestedValue) ||
        !std::isfinite(deltaSeconds) ||
        !std::isfinite(maximumUnitsPerSecond) ||
        deltaSeconds <= 0.0 ||
        deltaSeconds > 1.0 ||
        maximumUnitsPerSecond <= 0.0)
    {
        return previousValue;
    }
    const double maximumStep =
        deltaSeconds * maximumUnitsPerSecond;
    return previousValue +
        std::clamp(requestedValue - previousValue,
                   -maximumStep, maximumStep);
}
} // namespace latebrake::accessibility
