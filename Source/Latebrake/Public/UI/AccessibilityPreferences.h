#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace latebrake
{
enum class ColorVisionMode : std::uint8_t
{
    Standard,
    Protanopia,
    Deuteranopia,
    Tritanopia,
    Monochrome
};

enum class MotionPreference : std::uint8_t
{
    Full,
    Reduced,
    Minimal
};

struct AccessibilityPreferences final
{
    std::uint32_t SchemaVersion = 1;
    double HudScale = 1.0;
    double TextScale = 1.0;
    double CameraMotionScale = 1.0;
    double VibrationScale = 1.0;
    double MenuHoldSeconds = 0.0;
    ColorVisionMode ColorVision = ColorVisionMode::Standard;
    MotionPreference Motion = MotionPreference::Full;
    bool HighContrast = false;
    bool LargeFocusIndicator = false;
    bool PersistentTelemetryLabels = false;
    bool HoldInsteadOfRapidTap = false;
    bool ConfirmDestructiveActions = true;

    bool Valid() const noexcept
    {
        return SchemaVersion == 1 &&
               std::isfinite(HudScale) && HudScale >= 0.75 && HudScale <= 1.75 &&
               std::isfinite(TextScale) && TextScale >= 0.80 && TextScale <= 2.00 &&
               std::isfinite(CameraMotionScale) &&
               CameraMotionScale >= 0.0 && CameraMotionScale <= 1.0 &&
               std::isfinite(VibrationScale) &&
               VibrationScale >= 0.0 && VibrationScale <= 1.0 &&
               std::isfinite(MenuHoldSeconds) &&
               MenuHoldSeconds >= 0.0 && MenuHoldSeconds <= 1.5 &&
               static_cast<std::uint8_t>(ColorVision) <=
                   static_cast<std::uint8_t>(ColorVisionMode::Monochrome) &&
               static_cast<std::uint8_t>(Motion) <=
                   static_cast<std::uint8_t>(MotionPreference::Minimal);
    }
};

inline AccessibilityPreferences SanitizeAccessibilityPreferences(
    AccessibilityPreferences value) noexcept
{
    value.SchemaVersion = 1;
    value.HudScale = std::isfinite(value.HudScale)
        ? std::clamp(value.HudScale, 0.75, 1.75) : 1.0;
    value.TextScale = std::isfinite(value.TextScale)
        ? std::clamp(value.TextScale, 0.80, 2.00) : 1.0;
    value.CameraMotionScale = std::isfinite(value.CameraMotionScale)
        ? std::clamp(value.CameraMotionScale, 0.0, 1.0) : 1.0;
    value.VibrationScale = std::isfinite(value.VibrationScale)
        ? std::clamp(value.VibrationScale, 0.0, 1.0) : 1.0;
    value.MenuHoldSeconds = std::isfinite(value.MenuHoldSeconds)
        ? std::clamp(value.MenuHoldSeconds, 0.0, 1.5) : 0.0;
    if (static_cast<std::uint8_t>(value.ColorVision) >
        static_cast<std::uint8_t>(ColorVisionMode::Monochrome))
    {
        value.ColorVision = ColorVisionMode::Standard;
    }
    if (static_cast<std::uint8_t>(value.Motion) >
        static_cast<std::uint8_t>(MotionPreference::Minimal))
    {
        value.Motion = MotionPreference::Full;
    }
    return value;
}

enum class AccessibilityPreset : std::uint8_t
{
    Standard,
    ReducedMotion,
    Readability,
    LowVibration,
    MinimalMotionAndVibration
};

inline AccessibilityPreferences MakeAccessibilityPreset(
    AccessibilityPreset preset) noexcept
{
    AccessibilityPreferences value;
    switch (preset)
    {
        case AccessibilityPreset::ReducedMotion:
            value.Motion = MotionPreference::Reduced;
            value.CameraMotionScale = 0.35;
            break;
        case AccessibilityPreset::Readability:
            value.HudScale = 1.25;
            value.TextScale = 1.35;
            value.HighContrast = true;
            value.LargeFocusIndicator = true;
            value.PersistentTelemetryLabels = true;
            break;
        case AccessibilityPreset::LowVibration:
            value.VibrationScale = 0.20;
            break;
        case AccessibilityPreset::MinimalMotionAndVibration:
            value.Motion = MotionPreference::Minimal;
            value.CameraMotionScale = 0.0;
            value.VibrationScale = 0.0;
            value.LargeFocusIndicator = true;
            break;
        case AccessibilityPreset::Standard:
        default:
            break;
    }
    return value;
}

struct AccessibilityRuntimeReadout final
{
    double HudScale = 1.0;
    double TextScale = 1.0;
    double CameraMotionScale = 1.0;
    double VibrationScale = 1.0;
    bool AnimateMenuTransitions = true;
    bool AnimateCameraEffects = true;
    bool HighContrast = false;
    bool LargeFocusIndicator = false;
    bool PersistentTelemetryLabels = false;
};

inline AccessibilityRuntimeReadout ResolveAccessibilityRuntime(
    const AccessibilityPreferences& preferences) noexcept
{
    const auto value = SanitizeAccessibilityPreferences(preferences);
    AccessibilityRuntimeReadout out;
    out.HudScale = value.HudScale;
    out.TextScale = value.TextScale;
    out.CameraMotionScale = value.CameraMotionScale;
    out.VibrationScale = value.VibrationScale;
    out.HighContrast = value.HighContrast;
    out.LargeFocusIndicator = value.LargeFocusIndicator;
    out.PersistentTelemetryLabels = value.PersistentTelemetryLabels;
    out.AnimateMenuTransitions = value.Motion != MotionPreference::Minimal;
    out.AnimateCameraEffects = value.Motion == MotionPreference::Full &&
                               value.CameraMotionScale > 0.0;
    return out;
}
} // namespace latebrake
