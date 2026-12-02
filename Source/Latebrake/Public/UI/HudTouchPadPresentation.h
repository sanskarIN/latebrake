#pragma once

#include "UI/HudTimingRibbon.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
// Presentation-only styling for existing touch hit rectangles. The owner
// supplies the actual held state. This cannot change the active finger,
// input command, gesture, hit-test geometry, or underlying race state.
struct HudTouchPadPresentation final
{
    bool Valid = false;
    bool Pressed = false;
    HudTimingRect Background{};
    HudTimingRect CaptionBounds{};
    HudTimingRect PressRail{};
};

inline HudTouchPadPresentation CalculateHudTouchPadPresentation(
    double viewportWidth, double viewportHeight, HudTimingRect hit,
    bool pressed) noexcept
{
    const HudTimingRect viewport{0.0, 0.0, viewportWidth, viewportHeight};
    if (viewportWidth < 240.0 || viewportHeight < 240.0 ||
        viewportWidth > 20000.0 || viewportHeight > 20000.0 ||
        !ContainsHudTimingRect(viewport, hit) ||
        hit.Width < 12.0 || hit.Height < 12.0)
        return {};
    // Reserve the rail even when released, so pressing never moves text
    // under the finger or changes the apparent bounds of a control.
    const double insetX = std::clamp(hit.Width * 0.05, 1.0, 8.0);
    const double insetY = std::clamp(hit.Height * 0.08, 1.0, 5.0);
    const double railHeight = std::clamp(hit.Height * 0.08, 1.0, 4.0);
    const HudTimingRect rail{hit.X + insetX, hit.Y + hit.Height - insetY - railHeight,
        hit.Width - 2.0 * insetX, railHeight};
    const HudTimingRect caption{hit.X + insetX, hit.Y + insetY,
        hit.Width - 2.0 * insetX, rail.Y - hit.Y - 2.0 * insetY};
    if (!ContainsHudTimingRect(hit, rail) || !ContainsHudTimingRect(hit, caption) ||
        caption.Y + caption.Height >= rail.Y)
        return {};
    return {true, pressed, hit, caption, rail};
}

struct HudTouchPadCaption final
{
    bool Valid = false;
    bool Compact = false;
    HudTimingTextPlacement Placement{};
};

// Preserve a complete action label or a deliberate equivalent supplied by
// the renderer. Never invent a clipped word or omit a sign/number suffix.
// Bound font queries to six; prefer full text over an abbreviation.
template<typename Measure>
HudTouchPadCaption FitHudTouchPadCaption(const HudTouchPadPresentation& plan,
    double preferredScale, bool hasCompact, Measure&& measure)
{
    if (!plan.Valid || !ContainsHudTimingRect(plan.Background, plan.CaptionBounds) ||
        !ContainsHudTimingRect(plan.Background, plan.PressRail) ||
        plan.CaptionBounds.Y + plan.CaptionBounds.Height >= plan.PressRail.Y)
        return {};
    const auto full = FitHudTimingText(plan.CaptionBounds, preferredScale,
        [&](double s) { return measure(false, s); });
    if (full.Valid) return {true, false, full};
    if (hasCompact)
    {
        const auto compact = FitHudTimingText(plan.CaptionBounds, preferredScale,
            [&](double s) { return measure(true, s); });
        if (compact.Valid) return {true, true, compact};
    }
    return {};
}
} // namespace latebrake
