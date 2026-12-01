#pragma once

#include "Accessibility/ControlTypes.h"

#include <algorithm>
#include <cmath>

namespace latebrake::accessibility
{
struct HapticOutput final
{
    double engine = 0.0;
    double road = 0.0;
    double impact = 0.0;
    bool active = false;
};

inline HapticOutput ResolveHaptics(
    const HapticPreferences& preferences,
    double engineDemand,
    double roadDemand,
    double impactDemand) noexcept
{
    HapticOutput output;
    if (!preferences.Valid() || !preferences.enabled)
    {
        return output;
    }
    auto sanitize = [](double value) noexcept {
        return std::isfinite(value) ? std::clamp(value, 0.0, 1.0) : 0.0;
    };
    output.engine =
        sanitize(engineDemand) * preferences.engineStrength * preferences.masterStrength;
    output.road =
        sanitize(roadDemand) * preferences.roadStrength * preferences.masterStrength;
    output.impact =
        sanitize(impactDemand) * preferences.impactStrength * preferences.masterStrength;
    output.active =
        output.engine > 0.0 ||
        output.road > 0.0 ||
        output.impact > 0.0;
    return output;
}

struct MotionComfortOutput final
{
    double cameraShakeScale = 0.0;
    double speedFovScale = 0.0;
    double lookAheadScale = 0.0;
    bool horizonLock = false;
    bool valid = false;
};

inline MotionComfortOutput ResolveMotionComfort(
    const MotionComfortPreferences& preferences) noexcept
{
    MotionComfortOutput output;
    if (!preferences.Valid())
    {
        return output;
    }
    output.cameraShakeScale = preferences.cameraShakeScale;
    output.speedFovScale = preferences.speedFovScale;
    output.lookAheadScale = preferences.lookAheadScale;
    output.horizonLock = preferences.horizonLock;

    switch (preferences.preset)
    {
        case MotionComfortPreset::Reduced:
            output.cameraShakeScale = std::min(output.cameraShakeScale, 0.45);
            output.speedFovScale = std::min(output.speedFovScale, 0.55);
            output.lookAheadScale = std::min(output.lookAheadScale, 0.75);
            break;
        case MotionComfortPreset::Minimal:
            output.cameraShakeScale = 0.0;
            output.speedFovScale = 0.0;
            output.lookAheadScale = std::min(output.lookAheadScale, 0.35);
            output.horizonLock = true;
            break;
        case MotionComfortPreset::Full:
            break;
    }
    output.valid = true;
    return output;
}

struct ReadabilityOutput final
{
    double textScale = 1.0;
    double hudOpacity = 1.0;
    double contrast = 1.0;
    bool highContrastMarkers = false;
    bool reduceFlashing = false;
    bool colorIndependentSignals = false;
    bool valid = false;
};

inline double TextScaleFactor(TextScalePreset preset) noexcept
{
    switch (preset)
    {
        case TextScalePreset::Compact: return 0.9;
        case TextScalePreset::Large: return 1.25;
        case TextScalePreset::ExtraLarge: return 1.5;
        case TextScalePreset::Default: return 1.0;
    }
    return 1.0;
}

inline ReadabilityOutput ResolveReadability(
    const ReadabilityPreferences& preferences) noexcept
{
    ReadabilityOutput output;
    if (!preferences.Valid())
    {
        return output;
    }
    output.textScale = TextScaleFactor(preferences.textScale);
    output.hudOpacity = preferences.hudOpacity;
    output.contrast = preferences.contrast;
    output.highContrastMarkers = preferences.highContrastMarkers;
    output.reduceFlashing = preferences.reduceFlashing;
    output.colorIndependentSignals = preferences.colorIndependentSignals;
    output.valid = true;
    return output;
}

struct FlashPolicy final
{
    double maximumFrequencyHz = 0.0;
    double minimumHoldSeconds = 0.0;
    bool allowRapidPulse = false;
};

inline FlashPolicy ResolveFlashPolicy(
    const ReadabilityPreferences& preferences) noexcept
{
    if (!preferences.Valid())
    {
        return {};
    }
    if (preferences.reduceFlashing)
    {
        return {1.0, 0.75, false};
    }
    return {4.0, 0.12, true};
}

inline bool FlashTransitionAllowed(
    const FlashPolicy& policy,
    double previousTransitionSeconds,
    double nowSeconds) noexcept
{
    if (!std::isfinite(previousTransitionSeconds) ||
        !std::isfinite(nowSeconds) ||
        nowSeconds < previousTransitionSeconds ||
        policy.maximumFrequencyHz <= 0.0 ||
        policy.minimumHoldSeconds < 0.0)
    {
        return false;
    }
    const double elapsed = nowSeconds - previousTransitionSeconds;
    const double frequencyInterval = 1.0 / policy.maximumFrequencyHz;
    return elapsed >= std::max(policy.minimumHoldSeconds, frequencyInterval);
}

inline MotionComfortPreferences PresetMotionComfort(
    MotionComfortPreset preset) noexcept
{
    MotionComfortPreferences result;
    result.preset = preset;
    switch (preset)
    {
        case MotionComfortPreset::Full:
            result.cameraShakeScale = 1.0;
            result.speedFovScale = 1.0;
            result.lookAheadScale = 1.0;
            result.horizonLock = false;
            break;
        case MotionComfortPreset::Reduced:
            result.cameraShakeScale = 0.35;
            result.speedFovScale = 0.5;
            result.lookAheadScale = 0.7;
            result.horizonLock = false;
            break;
        case MotionComfortPreset::Minimal:
            result.cameraShakeScale = 0.0;
            result.speedFovScale = 0.0;
            result.lookAheadScale = 0.25;
            result.horizonLock = true;
            break;
    }
    return result;
}

inline ReadabilityPreferences HighReadabilityPreset() noexcept
{
    ReadabilityPreferences result;
    result.textScale = TextScalePreset::Large;
    result.hudOpacity = 1.0;
    result.contrast = 1.25;
    result.highContrastMarkers = true;
    result.reduceFlashing = true;
    result.colorIndependentSignals = true;
    return result;
}
} // namespace latebrake::accessibility
