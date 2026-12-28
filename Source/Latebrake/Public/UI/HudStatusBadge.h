#pragma once

#include <algorithm>
#include <cmath>

namespace latebrake
{
// Only geometry: the caller owns font measurement, text fitting, style,
// and whether to render a badge. There is no input or race-state authority.
inline constexpr double HudStatusBadgeMaximumPadding = 64.0;

struct HudStatusBadgeInput final
{
    double LaneLeft = 0.0;
    double LaneWidth = 0.0;
    double RowTop = 0.0;
    double RowBottomExclusive = 0.0;
    double TextWidth = 0.0;
    double TextHeight = 0.0;
    double DesiredPadX = 0.0;
    double DesiredPadY = 0.0;
};

struct HudStatusBadgeRect final
{
    double X = 0.0;
    double Y = 0.0;
    double Width = 0.0;
    double Height = 0.0;
};

struct HudStatusBadgeGeometry final
{
    bool Valid = false;
    HudStatusBadgeRect Backplate{};
    double TextX = 0.0;
    double TextY = 0.0;
    double PadX = 0.0;
    double PadY = 0.0;
};

inline HudStatusBadgeGeometry CalculateHudStatusBadgeGeometry(
    const HudStatusBadgeInput& in) noexcept
{
    if (!std::isfinite(in.LaneLeft) || in.LaneLeft < 0.0 ||
        !std::isfinite(in.LaneWidth) || in.LaneWidth <= 0.0 ||
        !std::isfinite(in.RowTop) || in.RowTop < 0.0 ||
        !std::isfinite(in.RowBottomExclusive) ||
        in.RowBottomExclusive <= in.RowTop ||
        !std::isfinite(in.TextWidth) || in.TextWidth <= 0.0 ||
        !std::isfinite(in.TextHeight) || in.TextHeight <= 0.0 ||
        !std::isfinite(in.DesiredPadX) || in.DesiredPadX < 0.0 ||
        !std::isfinite(in.DesiredPadY) || in.DesiredPadY < 0.0)
    {
        return {};
    }

    const double laneRight = in.LaneLeft + in.LaneWidth;
    const double rowHeight = in.RowBottomExclusive - in.RowTop;
    if (!std::isfinite(laneRight) || laneRight <= in.LaneLeft ||
        !std::isfinite(rowHeight) || in.TextWidth > in.LaneWidth ||
        in.TextHeight > rowHeight)
    {
        return {};
    }

    // Keep the complete fitted string. If the lane is tight, discard
    // decorative padding before falling back to the existing text draw.
    const double padX = std::min({in.DesiredPadX, HudStatusBadgeMaximumPadding,
        (in.LaneWidth - in.TextWidth) * 0.5});
    const double padY = std::min({in.DesiredPadY, HudStatusBadgeMaximumPadding,
        (rowHeight - in.TextHeight) * 0.5});
    const double width = std::min(in.LaneWidth, in.TextWidth + 2.0 * padX);
    const double height = std::min(rowHeight, in.TextHeight + 2.0 * padY);
    const double textX = in.LaneLeft + padX;
    const double textY = in.RowTop + padY;
    const double right = in.LaneLeft + width;
    const double bottom = in.RowTop + height;
    const double textRight = textX + in.TextWidth;
    const double textBottom = textY + in.TextHeight;
    if (!std::isfinite(right) || right <= in.LaneLeft || right > laneRight ||
        !std::isfinite(bottom) || bottom <= in.RowTop ||
        bottom > in.RowBottomExclusive || textRight <= textX ||
        textBottom <= textY || textRight > right || textBottom > bottom)
    {
        return {};
    }

    return {true, {in.LaneLeft, in.RowTop, width, height}, textX, textY, padX, padY};
}
} // namespace latebrake
