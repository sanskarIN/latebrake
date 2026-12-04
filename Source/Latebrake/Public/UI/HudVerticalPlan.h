#pragma once

#include "UI/HudLayout.h"
#include "UI/TouchControlLayout.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
// Vertical pixel layout for the EXISTING text HUD. This never changes
// physics, input ownership, race progression, saved records or rewards.
// Regular telemetry is budgeted; two dedicated status baselines stay
// available even when every optional driving statistic is present.
struct HudVerticalPlan final
{
    bool Valid = false;
    int MaxTelemetryLines = 0;
    double SaveWarningY = 0.0;
    double RaceStatusY = 0.0;
    double FooterY = 0.0;
};

// touchUI reflects the actual platform, not the compact layout flag:
// small Windows windows still need a footer; Android requires clear
// space before the GAS/BRAKE and steering hit-test rectangles.
inline HudVerticalPlan CalculateHudVerticalPlan(
    double width, double height, HudLayout layout, bool touchUI) noexcept
{
    if (!std::isfinite(width) || !std::isfinite(height) ||
        width < 240.0 || height < 240.0 ||
        !std::isfinite(layout.Scale) || layout.Scale <= 0.0 ||
        !std::isfinite(layout.Top) || layout.Top < 0.0 ||
        !std::isfinite(layout.LineHeight) || layout.LineHeight <= 0.0)
    {
        return {};
    }

    const double step = layout.LineHeight;
    const double outcomeY = touchUI
        ? height * 0.45
        : height - 54.0 * layout.Scale;
    const double saveY = outcomeY - step;
    const double footerY = height - 26.0 * layout.Scale;

    // DrawText text height varies with font, font size and DPI. Reserve
    // an extra quarter line below every ordinary telemetry baseline.
    const double lastTelemetryY = saveY - 1.25 * step;
    const double availableLines = (lastTelemetryY - layout.Top) / step;
    if (!std::isfinite(availableLines) || availableLines < 0.0 ||
        !std::isfinite(saveY) || !std::isfinite(footerY) ||
        saveY <= layout.Top || footerY <= outcomeY)
    {
        return {};
    }
    int maxLines = static_cast<int>(std::floor(
        std::min(availableLines, 79.0))) + 1;
    maxLines = std::clamp(maxLines, 0, 80);

    if (touchUI)
    {
        const TouchControlLayout pads =
            CalculateTouchControlLayout(width, height);
        if (!pads.Valid ||
            outcomeY + step > pads.Throttle.Y ||
            outcomeY + step > pads.Steering.Y)
        {
            return {};
        }
    }
    return {true, maxLines, saveY, outcomeY, footerY};
}
// Reserve two ordinary row slots for lap/gate and the authoritative clock.
// Informational headings and telemetry may never crowd out these readouts
// on minimum-size touch screens. The ribbon consumes exactly the same two
// reservations when its measured geometry fits. This is presentation-only.
inline constexpr int HudCriticalTimingRows = 2;
inline bool CanDrawHudTelemetryLine(const HudVerticalPlan& plan, int drawn,
    bool essentialTiming, bool timingCommitted) noexcept
{
    if (!plan.Valid || plan.MaxTelemetryLines < 0 ||
        plan.MaxTelemetryLines > 80 || drawn < 0 ||
        drawn >= plan.MaxTelemetryLines)
        return false;
    return essentialTiming || timingCommitted ||
        drawn < plan.MaxTelemetryLines - HudCriticalTimingRows;
}
} // namespace latebrake
