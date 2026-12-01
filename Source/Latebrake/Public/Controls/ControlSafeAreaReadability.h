#pragma once

#include "Controls/ControlTypes.h"
#include <algorithm>
#include <cmath>

namespace latebrake::controls
{
struct NormalizedRect final
{
    double Left = 0.0;
    double Top = 0.0;
    double Right = 1.0;
    double Bottom = 1.0;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Finite(Left) && Finite(Top) && Finite(Right) && Finite(Bottom) &&
               Left >= 0.0 && Top >= 0.0 && Right <= 1.0 && Bottom <= 1.0 &&
               Left < Right && Top < Bottom;
    }

    [[nodiscard]] double Width() const noexcept { return Right - Left; }
    [[nodiscard]] double Height() const noexcept { return Bottom - Top; }
};

struct SafeAreaPolicy final
{
    double HorizontalInset = 0.03;
    double VerticalInset = 0.04;
    double MinimumReadableWidth = 0.60;
    double MinimumReadableHeight = 0.55;
    double LargeTextExtraInset = 0.01;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Finite(HorizontalInset) && HorizontalInset >= 0.0 && HorizontalInset <= 0.20 &&
               Finite(VerticalInset) && VerticalInset >= 0.0 && VerticalInset <= 0.20 &&
               Finite(MinimumReadableWidth) && MinimumReadableWidth >= 0.4 && MinimumReadableWidth <= 1.0 &&
               Finite(MinimumReadableHeight) && MinimumReadableHeight >= 0.4 && MinimumReadableHeight <= 1.0 &&
               Finite(LargeTextExtraInset) && LargeTextExtraInset >= 0.0 && LargeTextExtraInset <= 0.1;
    }
};

struct SafeAreaReview final
{
    NormalizedRect Requested{};
    NormalizedRect Adjusted{};
    double EffectiveHudScale = 1.0;
    double EffectiveUiScale = 1.0;
    bool Clamped = false;
    bool Readable = false;
    bool Valid = false;
};

inline SafeAreaReview ReviewSafeArea(NormalizedRect requested,
                                     const AccessibilityOptions& options,
                                     SafeAreaPolicy policy = {}) noexcept
{
    SafeAreaReview result;
    result.Requested = requested;
    if (!requested.Valid() || !options.Valid() || !policy.Valid()) return result;
    double h = policy.HorizontalInset;
    double v = policy.VerticalInset;
    if (options.LargeTelemetryText)
    {
        h += policy.LargeTextExtraInset;
        v += policy.LargeTextExtraInset;
    }
    result.Adjusted.Left = std::max(requested.Left, h);
    result.Adjusted.Right = std::min(requested.Right, 1.0 - h);
    result.Adjusted.Top = std::max(requested.Top, v);
    result.Adjusted.Bottom = std::min(requested.Bottom, 1.0 - v);
    if (!result.Adjusted.Valid()) return result;
    result.Clamped = !Approx(result.Adjusted.Left, requested.Left) ||
                     !Approx(result.Adjusted.Right, requested.Right) ||
                     !Approx(result.Adjusted.Top, requested.Top) ||
                     !Approx(result.Adjusted.Bottom, requested.Bottom);
    result.EffectiveHudScale = options.HudScale;
    result.EffectiveUiScale = options.UiScale;
    result.Readable = result.Adjusted.Width() >= policy.MinimumReadableWidth &&
                      result.Adjusted.Height() >= policy.MinimumReadableHeight;
    result.Valid = true;
    return result;
}

struct ReadabilityBudget final
{
    double AvailableWidth = 0.0;
    double AvailableHeight = 0.0;
    double RecommendedLineLength = 0.0;
    double RecommendedTouchSize = 0.0;
    std::size_t RecommendedVisibleRows = 0;
    bool RequiresPaging = false;
    bool Valid = false;
};

inline ReadabilityBudget BuildReadabilityBudget(const SafeAreaReview& safe,
                                                 const AccessibilityOptions& options,
                                                 std::size_t requestedRows) noexcept
{
    ReadabilityBudget result;
    if (!safe.Valid || !options.Valid() || requestedRows == 0 || requestedRows > 200) return result;
    result.AvailableWidth = safe.Adjusted.Width();
    result.AvailableHeight = safe.Adjusted.Height();
    result.RecommendedLineLength = std::clamp(72.0 * result.AvailableWidth / options.UiScale,
                                               24.0, 96.0);
    result.RecommendedTouchSize = std::clamp(0.065 * options.TouchTargetScale, 0.055, 0.14);
    const double rowHeight = std::clamp(0.045 * options.UiScale, 0.035, 0.09);
    result.RecommendedVisibleRows = std::max<std::size_t>(1,
        static_cast<std::size_t>(std::floor(result.AvailableHeight / rowHeight)));
    result.RequiresPaging = requestedRows > result.RecommendedVisibleRows;
    result.Valid = Finite(result.RecommendedLineLength) && Finite(result.RecommendedTouchSize);
    return result;
}

} // namespace latebrake::controls
