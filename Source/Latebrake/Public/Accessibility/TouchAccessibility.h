#pragma once

#include "Accessibility/ControlTypes.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace latebrake::accessibility
{
enum class TouchHandedness : std::uint8_t
{
    Balanced,
    LeftDominant,
    RightDominant,
};

struct TouchAccessibilityPreferences final
{
    TouchHandedness handedness = TouchHandedness::Balanced;
    double targetScale = 1.0;
    double holdScale = 1.0;
    double edgeInsetScale = 1.0;
    bool separateBrakeAndThrottle = true;
    bool requireFreshPressForCommands = true;

    bool Valid() const noexcept
    {
        return std::isfinite(targetScale) &&
               targetScale >= 0.8 &&
               targetScale <= 1.8 &&
               std::isfinite(holdScale) &&
               holdScale >= 0.75 &&
               holdScale <= 2.0 &&
               std::isfinite(edgeInsetScale) &&
               edgeInsetScale >= 0.5 &&
               edgeInsetScale <= 2.0;
    }
};

struct TouchLayoutMetrics final
{
    double minimumTargetPixels = 0.0;
    double edgeInsetPixels = 0.0;
    double commandHoldSeconds = 0.0;
    double leftControlFraction = 0.5;
    double rightControlFraction = 0.5;
    bool valid = false;
};

inline TouchLayoutMetrics ResolveTouchLayout(
    const TouchAccessibilityPreferences& preferences,
    double viewportWidth,
    double viewportHeight,
    double dpiScale) noexcept
{
    TouchLayoutMetrics result;
    if (!preferences.Valid() ||
        !std::isfinite(viewportWidth) ||
        !std::isfinite(viewportHeight) ||
        !std::isfinite(dpiScale) ||
        viewportWidth < 320.0 ||
        viewportHeight < 240.0 ||
        dpiScale <= 0.0 ||
        dpiScale > 8.0)
    {
        return result;
    }

    const double shortEdge = std::min(viewportWidth, viewportHeight);
    const double baseTarget =
        std::clamp(shortEdge * 0.105, 44.0 * dpiScale, 96.0 * dpiScale);
    result.minimumTargetPixels =
        std::min(shortEdge * 0.22, baseTarget * preferences.targetScale);
    result.edgeInsetPixels =
        std::clamp(
            12.0 * dpiScale * preferences.edgeInsetScale,
            8.0 * dpiScale,
            shortEdge * 0.08);
    result.commandHoldSeconds =
        std::clamp(0.35 * preferences.holdScale, 0.25, 0.8);

    switch (preferences.handedness)
    {
        case TouchHandedness::LeftDominant:
            result.leftControlFraction = 0.6;
            result.rightControlFraction = 0.4;
            break;
        case TouchHandedness::RightDominant:
            result.leftControlFraction = 0.4;
            result.rightControlFraction = 0.6;
            break;
        case TouchHandedness::Balanced:
            result.leftControlFraction = 0.5;
            result.rightControlFraction = 0.5;
            break;
    }
    result.valid = true;
    return result;
}

inline bool TouchCommandCanActivate(
    const TouchAccessibilityPreferences& preferences,
    bool beganInside,
    bool freshPress,
    double heldSeconds,
    double requiredHoldSeconds) noexcept
{
    if (!preferences.Valid() ||
        !std::isfinite(heldSeconds) ||
        !std::isfinite(requiredHoldSeconds) ||
        heldSeconds < 0.0 ||
        requiredHoldSeconds < 0.0 ||
        !beganInside)
    {
        return false;
    }
    if (preferences.requireFreshPressForCommands && !freshPress)
    {
        return false;
    }
    return heldSeconds >= requiredHoldSeconds;
}
} // namespace latebrake::accessibility
