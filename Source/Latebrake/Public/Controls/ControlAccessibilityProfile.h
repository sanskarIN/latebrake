#pragma once

#include "Controls/ControlTypes.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace latebrake::controls
{
struct AccessibilityCapabilities final
{
    bool SupportsHudScale = true;
    bool SupportsUiScale = true;
    bool SupportsCameraShake = true;
    bool SupportsFovMotion = true;
    bool SupportsRumble = true;
    bool SupportsSteeringAssist = true;
    bool SupportsThrottleAssist = true;
    bool SupportsBrakeAssist = true;
    bool SupportsTouchTargetScale = true;
    bool SupportsContrast = true;
    bool SupportsHoldToggle = true;
    bool SupportsStickyNavigation = true;
    bool SupportsReduceFlashing = true;
    bool SupportsHighContrast = true;
    bool SupportsLargeTelemetry = true;
    bool SupportsOneHandedLayout = true;
};

struct AccessibilityAdmission final
{
    AccessibilityOptions Requested{};
    AccessibilityOptions Applied{};
    std::uint32_t UnsupportedMask = 0;
    std::uint32_t ClampedMask = 0;
    bool ChangesRaceRules = false;
    bool ChangesOfficialTiming = false;
    bool ChangesProgression = false;
    bool RequiresRestart = false;
    bool Valid = false;
};

enum AccessibilityFieldBit : std::uint32_t
{
    AccessibilityHudScale = 1u << 0,
    AccessibilityUiScale = 1u << 1,
    AccessibilityCameraShake = 1u << 2,
    AccessibilityFovMotion = 1u << 3,
    AccessibilityRumble = 1u << 4,
    AccessibilitySteeringAssist = 1u << 5,
    AccessibilityThrottleAssist = 1u << 6,
    AccessibilityBrakeAssist = 1u << 7,
    AccessibilityTouchTarget = 1u << 8,
    AccessibilityContrast = 1u << 9,
    AccessibilityHoldToggle = 1u << 10,
    AccessibilityStickyNav = 1u << 11,
    AccessibilityReduceFlashing = 1u << 12,
    AccessibilityHighContrast = 1u << 13,
    AccessibilityLargeTelemetry = 1u << 14,
    AccessibilityOneHanded = 1u << 15,
};

inline AccessibilityOptions SanitizeAccessibility(AccessibilityOptions value,
                                                  std::uint32_t* clampedMask = nullptr) noexcept
{
    std::uint32_t mask = 0;
    const auto clamp = [&](double input, double low, double high, std::uint32_t bit) noexcept
    {
        const double fallback = low <= 1.0 && 1.0 <= high ? 1.0 : low;
        if (!Finite(input))
        {
            mask |= bit;
            return fallback;
        }
        const double output = std::clamp(input, low, high);
        if (output != input) mask |= bit;
        return output;
    };
    value.HudScale = clamp(value.HudScale, 0.75, 2.0, AccessibilityHudScale);
    value.UiScale = clamp(value.UiScale, 0.75, 2.0, AccessibilityUiScale);
    value.CameraShakeScale = clamp(value.CameraShakeScale, 0.0, 1.0, AccessibilityCameraShake);
    value.CameraFovMotionScale = clamp(value.CameraFovMotionScale, 0.0, 1.0, AccessibilityFovMotion);
    value.RumbleScale = clamp(value.RumbleScale, 0.0, 1.0, AccessibilityRumble);
    value.SteeringAssist = clamp(value.SteeringAssist, 0.0, 1.0, AccessibilitySteeringAssist);
    value.ThrottleAssist = clamp(value.ThrottleAssist, 0.0, 1.0, AccessibilityThrottleAssist);
    value.BrakeAssist = clamp(value.BrakeAssist, 0.0, 1.0, AccessibilityBrakeAssist);
    value.TouchTargetScale = clamp(value.TouchTargetScale, 1.0, 2.0, AccessibilityTouchTarget);
    value.TextContrastBoost = clamp(value.TextContrastBoost, 0.0, 1.0, AccessibilityContrast);
    if (clampedMask) *clampedMask = mask;
    return value;
}

inline AccessibilityAdmission AdmitAccessibility(
    AccessibilityOptions requested,
    AccessibilityCapabilities capabilities = {}) noexcept
{
    AccessibilityAdmission result;
    result.Requested = requested;
    result.Applied = SanitizeAccessibility(requested, &result.ClampedMask);

    const auto rejectDouble = [&](bool supported, double& field, double fallback,
                                  std::uint32_t bit) noexcept
    {
        if (!supported)
        {
            field = fallback;
            result.UnsupportedMask |= bit;
        }
    };
    const auto rejectBool = [&](bool supported, bool& field, std::uint32_t bit) noexcept
    {
        if (!supported && field)
        {
            field = false;
            result.UnsupportedMask |= bit;
        }
    };

    rejectDouble(capabilities.SupportsHudScale, result.Applied.HudScale, 1.0, AccessibilityHudScale);
    rejectDouble(capabilities.SupportsUiScale, result.Applied.UiScale, 1.0, AccessibilityUiScale);
    rejectDouble(capabilities.SupportsCameraShake, result.Applied.CameraShakeScale, 1.0, AccessibilityCameraShake);
    rejectDouble(capabilities.SupportsFovMotion, result.Applied.CameraFovMotionScale, 1.0, AccessibilityFovMotion);
    rejectDouble(capabilities.SupportsRumble, result.Applied.RumbleScale, 1.0, AccessibilityRumble);
    rejectDouble(capabilities.SupportsSteeringAssist, result.Applied.SteeringAssist, 0.0, AccessibilitySteeringAssist);
    rejectDouble(capabilities.SupportsThrottleAssist, result.Applied.ThrottleAssist, 0.0, AccessibilityThrottleAssist);
    rejectDouble(capabilities.SupportsBrakeAssist, result.Applied.BrakeAssist, 0.0, AccessibilityBrakeAssist);
    rejectDouble(capabilities.SupportsTouchTargetScale, result.Applied.TouchTargetScale, 1.0, AccessibilityTouchTarget);
    rejectDouble(capabilities.SupportsContrast, result.Applied.TextContrastBoost, 0.0, AccessibilityContrast);
    rejectBool(capabilities.SupportsHoldToggle, result.Applied.HoldToToggle, AccessibilityHoldToggle);
    rejectBool(capabilities.SupportsStickyNavigation, result.Applied.StickyMenuNavigation, AccessibilityStickyNav);
    rejectBool(capabilities.SupportsReduceFlashing, result.Applied.ReduceFlashing, AccessibilityReduceFlashing);
    rejectBool(capabilities.SupportsHighContrast, result.Applied.HighContrastUi, AccessibilityHighContrast);
    rejectBool(capabilities.SupportsLargeTelemetry, result.Applied.LargeTelemetryText, AccessibilityLargeTelemetry);
    rejectBool(capabilities.SupportsOneHandedLayout, result.Applied.OneHandedLayout, AccessibilityOneHanded);

    result.Valid = result.Applied.Valid();
    return result;
}

inline AccessibilityOptions PresetOptions(AccessibilityPreset preset) noexcept
{
    AccessibilityOptions options;
    switch (preset)
    {
    case AccessibilityPreset::Default:
        break;
    case AccessibilityPreset::ReducedMotion:
        options.CameraShakeScale = 0.0;
        options.CameraFovMotionScale = 0.0;
        options.ReduceFlashing = true;
        break;
    case AccessibilityPreset::HighReadability:
        options.HudScale = 1.25;
        options.UiScale = 1.20;
        options.TouchTargetScale = 1.25;
        options.TextContrastBoost = 0.65;
        options.HighContrastUi = true;
        options.LargeTelemetryText = true;
        break;
    case AccessibilityPreset::OneHanded:
        options.OneHandedLayout = true;
        options.TouchTargetScale = 1.35;
        options.StickyMenuNavigation = true;
        options.HoldToToggle = true;
        break;
    case AccessibilityPreset::LowDexterity:
        options.TouchTargetScale = 1.55;
        options.HoldToToggle = true;
        options.StickyMenuNavigation = true;
        options.SteeringAssist = 0.30;
        options.BrakeAssist = 0.20;
        break;
    case AccessibilityPreset::ReducedRumble:
        options.RumbleScale = 0.20;
        break;
    case AccessibilityPreset::Custom:
        break;
    }
    return options;
}

inline AccessibilityPreset DetectPreset(const AccessibilityOptions& value) noexcept
{
    if (!value.Valid()) return AccessibilityPreset::Custom;
    for (AccessibilityPreset preset : {AccessibilityPreset::Default,
                                       AccessibilityPreset::ReducedMotion,
                                       AccessibilityPreset::HighReadability,
                                       AccessibilityPreset::OneHanded,
                                       AccessibilityPreset::LowDexterity,
                                       AccessibilityPreset::ReducedRumble})
    {
        const auto expected = PresetOptions(preset);
        const bool doubles = Approx(value.HudScale, expected.HudScale) &&
            Approx(value.UiScale, expected.UiScale) &&
            Approx(value.CameraShakeScale, expected.CameraShakeScale) &&
            Approx(value.CameraFovMotionScale, expected.CameraFovMotionScale) &&
            Approx(value.RumbleScale, expected.RumbleScale) &&
            Approx(value.SteeringAssist, expected.SteeringAssist) &&
            Approx(value.ThrottleAssist, expected.ThrottleAssist) &&
            Approx(value.BrakeAssist, expected.BrakeAssist) &&
            Approx(value.TouchTargetScale, expected.TouchTargetScale) &&
            Approx(value.TextContrastBoost, expected.TextContrastBoost);
        const bool flags = value.HoldToToggle == expected.HoldToToggle &&
            value.StickyMenuNavigation == expected.StickyMenuNavigation &&
            value.ReduceFlashing == expected.ReduceFlashing &&
            value.HighContrastUi == expected.HighContrastUi &&
            value.LargeTelemetryText == expected.LargeTelemetryText &&
            value.OneHandedLayout == expected.OneHandedLayout;
        if (doubles && flags) return preset;
    }
    return AccessibilityPreset::Custom;
}

struct AccessibilityDelta final
{
    double VisualMagnitude = 0.0;
    double MotionReduction = 0.0;
    double AssistanceMagnitude = 0.0;
    double TouchMagnitude = 0.0;
    std::size_t ChangedFlags = 0;
    bool Valid = false;
};

inline AccessibilityDelta CompareAccessibility(const AccessibilityOptions& first,
                                                const AccessibilityOptions& second) noexcept
{
    AccessibilityDelta result;
    if (!first.Valid() || !second.Valid()) return result;
    result.VisualMagnitude = std::abs(first.HudScale - second.HudScale) +
        std::abs(first.UiScale - second.UiScale) +
        std::abs(first.TextContrastBoost - second.TextContrastBoost);
    result.MotionReduction = (first.CameraShakeScale - second.CameraShakeScale) +
        (first.CameraFovMotionScale - second.CameraFovMotionScale) +
        (first.RumbleScale - second.RumbleScale);
    result.AssistanceMagnitude = std::abs(first.SteeringAssist - second.SteeringAssist) +
        std::abs(first.ThrottleAssist - second.ThrottleAssist) +
        std::abs(first.BrakeAssist - second.BrakeAssist);
    result.TouchMagnitude = std::abs(first.TouchTargetScale - second.TouchTargetScale);
    result.ChangedFlags =
        static_cast<std::size_t>(first.HoldToToggle != second.HoldToToggle) +
        static_cast<std::size_t>(first.StickyMenuNavigation != second.StickyMenuNavigation) +
        static_cast<std::size_t>(first.ReduceFlashing != second.ReduceFlashing) +
        static_cast<std::size_t>(first.HighContrastUi != second.HighContrastUi) +
        static_cast<std::size_t>(first.LargeTelemetryText != second.LargeTelemetryText) +
        static_cast<std::size_t>(first.OneHandedLayout != second.OneHandedLayout);
    result.Valid = Finite(result.VisualMagnitude) && Finite(result.MotionReduction) &&
                   Finite(result.AssistanceMagnitude) && Finite(result.TouchMagnitude);
    return result;
}

} // namespace latebrake::controls
