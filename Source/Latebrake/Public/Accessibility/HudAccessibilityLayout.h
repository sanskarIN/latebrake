#pragma once

#include "Accessibility/AccessibilityPreferences.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::accessibility
{
struct HudRect final
{
    double x = 0.0;
    double y = 0.0;
    double width = 0.0;
    double height = 0.0;

    bool Valid() const noexcept
    {
        return std::isfinite(x) && std::isfinite(y) &&
               std::isfinite(width) && std::isfinite(height) &&
               x >= 0.0 && y >= 0.0 && width > 0.0 && height > 0.0;
    }

    bool Intersects(const HudRect& other) const noexcept
    {
        if (!Valid() || !other.Valid())
        {
            return false;
        }
        return x < other.x + other.width &&
               x + width > other.x &&
               y < other.y + other.height &&
               y + height > other.y;
    }
};

enum class HudRegionKind : std::uint8_t
{
    PrimaryRace,
    SafetyCue,
    Caption,
    Prompt,
    SecondaryTelemetry,
};

struct HudRegion final
{
    HudRegionKind kind = HudRegionKind::PrimaryRace;
    HudRect rect{};
    int priority = 0;
    bool visible = false;
};

struct HudAccessibilityPlan final
{
    std::array<HudRegion, 5> regions{};
    double textScale = 1.0;
    double safeInset = 0.0;
    bool compact = false;
    bool valid = false;
};

inline HudAccessibilityPlan BuildHudAccessibilityPlan(
    const ReadabilityPreferences& preferences,
    double viewportWidth,
    double viewportHeight,
    double dpiScale,
    bool captionsEnabled,
    bool promptsEnabled) noexcept
{
    HudAccessibilityPlan plan;
    const auto readability = ResolveReadability(preferences);
    if (!readability.valid ||
        !std::isfinite(viewportWidth) ||
        !std::isfinite(viewportHeight) ||
        !std::isfinite(dpiScale) ||
        viewportWidth < 640.0 ||
        viewportHeight < 360.0 ||
        dpiScale <= 0.0 || dpiScale > 8.0)
    {
        return plan;
    }

    plan.textScale = readability.textScale;
    const double shortEdge = std::min(viewportWidth, viewportHeight);
    plan.safeInset = std::clamp(
        18.0 * dpiScale * plan.textScale,
        12.0,
        shortEdge * 0.08);
    plan.compact =
        viewportWidth / viewportHeight < 1.55 ||
        viewportWidth < 1000.0 ||
        plan.textScale > 1.35;

    const double usableWidth = viewportWidth - 2.0 * plan.safeInset;
    const double usableHeight = viewportHeight - 2.0 * plan.safeInset;
    const double primaryHeight =
        std::clamp(86.0 * plan.textScale, 70.0, usableHeight * 0.24);
    const double safetyWidth =
        std::min(usableWidth * 0.72, 760.0 * plan.textScale);
    const double safetyHeight =
        std::clamp(68.0 * plan.textScale, 56.0, usableHeight * 0.20);
    const double captionHeight =
        captionsEnabled
        ? std::clamp(92.0 * plan.textScale, 74.0, usableHeight * 0.25)
        : 0.0;
    const double promptHeight =
        promptsEnabled
        ? std::clamp(54.0 * plan.textScale, 44.0, usableHeight * 0.15)
        : 0.0;

    plan.regions[0] = {
        HudRegionKind::PrimaryRace,
        {plan.safeInset, plan.safeInset,
         plan.compact ? usableWidth * 0.62 : usableWidth * 0.48,
         primaryHeight},
        90, true};
    plan.regions[1] = {
        HudRegionKind::SafetyCue,
        {(viewportWidth - safetyWidth) * 0.5,
         plan.safeInset + primaryHeight + 12.0,
         safetyWidth, safetyHeight},
        100, true};
    plan.regions[2] = {
        HudRegionKind::Caption,
        {plan.safeInset + usableWidth * 0.12,
         viewportHeight - plan.safeInset - captionHeight,
         usableWidth * 0.76, captionHeight},
        80, captionsEnabled};
    plan.regions[3] = {
        HudRegionKind::Prompt,
        {viewportWidth - plan.safeInset - usableWidth * 0.30,
         plan.safeInset,
         usableWidth * 0.30, promptHeight},
        60, promptsEnabled};
    plan.regions[4] = {
        HudRegionKind::SecondaryTelemetry,
        {plan.safeInset,
         viewportHeight - plan.safeInset -
             (captionsEnabled ? captionHeight + 12.0 : primaryHeight),
         plan.compact ? usableWidth * 0.34 : usableWidth * 0.27,
         primaryHeight},
        30, !plan.compact};

    for (auto& region : plan.regions)
    {
        if (!region.visible)
        {
            region.rect = {};
            continue;
        }
        if (!region.rect.Valid() ||
            region.rect.x + region.rect.width > viewportWidth + 1e-9 ||
            region.rect.y + region.rect.height > viewportHeight + 1e-9)
        {
            return HudAccessibilityPlan{};
        }
    }

    // Safety cue can intentionally overlay visual gameplay but not caption or
    // prompt text. Text-bearing regions should remain disjoint.
    if (plan.regions[2].visible &&
        plan.regions[3].visible &&
        plan.regions[2].rect.Intersects(plan.regions[3].rect))
    {
        return HudAccessibilityPlan{};
    }
    plan.valid = true;
    return plan;
}
} // namespace latebrake::accessibility
