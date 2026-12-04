#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace latebrake
{
// All data is observational. A displayed lap, gate, or time cannot grant
// a checkpoint, advance a clock, start a race, or persist a result.
inline constexpr double HudTimingMaxSeconds = 3599999.0;
inline constexpr int HudTimingRibbonRows = 2;
inline constexpr std::size_t HudTimingTileCount = 3;

struct HudTimingClock final
{
    bool Valid = false;
    int Minutes = 0;
    int Seconds = 0;
    int Hundredths = 0;
};

inline HudTimingClock ReadHudTimingClock(double seconds) noexcept
{
    if (!std::isfinite(seconds) || seconds < 0.0 || seconds > HudTimingMaxSeconds)
        return {};
    // Round once, before splitting minutes and seconds. In particular,
    // 59.999 seconds is 01:00.00, never the impossible 00:60.00.
    const auto ticks = static_cast<std::int64_t>(std::llround(seconds * 100.0));
    return {true, static_cast<int>(ticks / 6000),
        static_cast<int>((ticks / 100) % 60), static_cast<int>(ticks % 100)};
}

struct HudTimingProgress final
{
    bool Valid = false;
    bool Finished = false;
    int Lap = 0;
    int Laps = 0;
    int NextGate = 0; // Zero on completion: there is no next gate.
    int Gates = 0;
};

inline HudTimingProgress ReadHudTimingProgress(int completed, int required,
    int next, int checkpoints, bool finished) noexcept
{
    if (required <= 0 || checkpoints <= 0 || checkpoints > 256 ||
        required > std::numeric_limits<int>::max() / checkpoints ||
        completed < 0 || completed > required || next < 0 || next >= checkpoints ||
        finished != (completed == required) || (finished && next != 0))
        return {};
    return {true, finished, finished ? required : completed + 1,
        required, finished ? 0 : next + 1, checkpoints};
}

struct HudTimingRect final
{
    double X = 0.0;
    double Y = 0.0;
    double Width = 0.0;
    double Height = 0.0;
};

inline bool ValidHudTimingRect(HudTimingRect rect) noexcept
{
    const double right = rect.X + rect.Width, bottom = rect.Y + rect.Height;
    return std::isfinite(rect.X) && std::isfinite(rect.Y) &&
        std::isfinite(rect.Width) && std::isfinite(rect.Height) &&
        std::isfinite(right) && std::isfinite(bottom) && rect.X >= 0.0 &&
        rect.Y >= 0.0 && rect.Width > 0.0 && rect.Height > 0.0 &&
        right > rect.X && bottom > rect.Y;
}

inline bool ContainsHudTimingRect(HudTimingRect outer, HudTimingRect inner) noexcept
{
    return ValidHudTimingRect(outer) && ValidHudTimingRect(inner) &&
        inner.X >= outer.X && inner.Y >= outer.Y &&
        inner.X + inner.Width <= outer.X + outer.Width &&
        inner.Y + inner.Height <= outer.Y + outer.Height;
}

struct HudTimingTileLayout final
{
    HudTimingRect Background{};
    HudTimingRect Label{};
    HudTimingRect Value{};
};

struct HudTimingRibbonLayout final
{
    bool Valid = false;
    HudTimingRect Lane{};
    std::array<HudTimingTileLayout, HudTimingTileCount> Tiles{};
    double NextY = 0.0;
    int ReservedRows = 0;
};

// Exactly two existing text baselines are replaced. The caller supplies
// the already-protected left lane and the existing vertical row budget.
// The ribbon is never allowed to consume extra telemetry rows.
inline HudTimingRibbonLayout CalculateHudTimingRibbon(double viewportWidth,
    double viewportHeight, double left, double y, double safeWidth,
    double lineHeight, double scale, int remainingRows, double saveWarningY,
    bool compact, bool touch, bool running) noexcept
{
    if (compact || touch || !running || remainingRows < HudTimingRibbonRows ||
        remainingRows > 80 || !std::isfinite(viewportWidth) ||
        !std::isfinite(viewportHeight) || viewportWidth < 900.0 ||
        viewportHeight < 600.0 || viewportWidth > 20000.0 || viewportHeight > 20000.0 ||
        !std::isfinite(scale) || scale < 0.6 || scale > 1.2 ||
        !std::isfinite(lineHeight) || lineHeight < 18.0 || lineHeight > 50.0 ||
        !std::isfinite(saveWarningY) || saveWarningY >= viewportHeight ||
        !std::isfinite(safeWidth) || safeWidth < 320.0 * scale)
        return {};
    const double gap = 6.0 * scale;
    const double width = std::min(safeWidth, 680.0 * scale);
    const double height = HudTimingRibbonRows * lineHeight - gap;
    HudTimingRibbonLayout out;
    out.Lane = {left, y, width, height};
    out.NextY = y + HudTimingRibbonRows * lineHeight;
    if (!ContainsHudTimingRect({0, 0, viewportWidth, viewportHeight}, out.Lane) ||
        !std::isfinite(out.NextY) || out.NextY > saveWarningY ||
        out.NextY <= y + height)
        return {};
    const double usable = width - 2.0 * gap;
    const double lapW = usable * 0.27;
    const double gateW = usable * 0.27;
    // The clock has the widest cell; the final cell absorbs FP rounding.
    const std::array<double, HudTimingTileCount> widths{
        lapW, gateW, usable - lapW - gateW};
    const double inset = 6.0 * scale;
    double x = left;
    for (std::size_t i = 0; i < out.Tiles.size(); ++i)
    {
        const double cellW = i + 1 == out.Tiles.size()
            ? left + width - x : widths[i];
        auto& tile = out.Tiles[i];
        tile.Background = {x, y, cellW, height};
        const double split = y + height * 0.46;
        tile.Label = {x + inset, y + 2.0 * scale,
            cellW - 2.0 * inset, split - y - 3.0 * scale};
        tile.Value = {x + inset, split,
            cellW - 2.0 * inset, y + height - split - 3.0 * scale};
        if (!ContainsHudTimingRect(out.Lane, tile.Background) ||
            !ContainsHudTimingRect(tile.Background, tile.Label) ||
            !ContainsHudTimingRect(tile.Background, tile.Value) ||
            tile.Label.Y + tile.Label.Height > tile.Value.Y)
            return {};
        if (i > 0 && tile.Background.X < out.Tiles[i - 1].Background.X +
            out.Tiles[i - 1].Background.Width)
            return {};
        x += cellW + gap;
    }
    out.ReservedRows = HudTimingRibbonRows;
    out.Valid = true;
    return out;
}

struct HudTimingExtent final { double Width = 0.0; double Height = 0.0; };
struct HudTimingTextPlacement final
{
    bool Valid = false;
    double X = 0.0;
    double Y = 0.0;
    double Scale = 0.0;
};

// The callback supplies actual glyph dimensions at each candidate scale.
// No truncation of essential numbers, no unbounded retry, no hidden text.
template<typename Measure>
HudTimingTextPlacement FitHudTimingText(HudTimingRect rect, double preferred,
    Measure&& measure)
{
    if (!ValidHudTimingRect(rect) || !std::isfinite(preferred) ||
        preferred < 0.6 || preferred > 1.5)
        return {};
    for (double factor : {1.0, 0.9, 0.8})
    {
        const double scale = preferred * factor;
        if (scale < 0.6) continue;
        const auto size = measure(scale);
        if (!std::isfinite(size.Width) || !std::isfinite(size.Height) ||
            size.Width <= 0.0 || size.Height <= 0.0 ||
            size.Width > rect.Width || size.Height > rect.Height)
            continue;
        const HudTimingRect placed{rect.X + (rect.Width - size.Width) * 0.5,
            rect.Y + (rect.Height - size.Height) * 0.5, size.Width, size.Height};
        if (ContainsHudTimingRect(rect, placed))
            return {true, placed.X, placed.Y, scale};
    }
    return {};
}

struct HudTimingRibbonTextPlan final
{
    bool Valid = false;
    std::array<HudTimingTextPlacement, HudTimingTileCount> Labels{};
    std::array<HudTimingTextPlacement, HudTimingTileCount> Values{};
};

// All-or-nothing: only suppress the legacy essential text when every
// label and value has a measured, contained placement.
template<typename Measure>
HudTimingRibbonTextPlan MeasureHudTimingRibbon(const HudTimingRibbonLayout& layout,
    double scale, Measure&& measure)
{
    HudTimingRibbonTextPlan result;
    if (!layout.Valid || layout.ReservedRows != HudTimingRibbonRows ||
        !std::isfinite(scale) || scale < 0.6 || scale > 1.2)
        return {};
    for (std::size_t i = 0; i < layout.Tiles.size(); ++i)
    {
        const auto& tile = layout.Tiles[i];
        if (!ContainsHudTimingRect(layout.Lane, tile.Background) ||
            !ContainsHudTimingRect(tile.Background, tile.Label) ||
            !ContainsHudTimingRect(tile.Background, tile.Value) ||
            tile.Label.Y + tile.Label.Height > tile.Value.Y)
            return {};
        if (i > 0 && tile.Background.X < layout.Tiles[i - 1].Background.X +
            layout.Tiles[i - 1].Background.Width)
            return {};
        result.Labels[i] = FitHudTimingText(tile.Label, std::max(0.6, 0.82 * scale),
            [&](double s) { return measure(i, false, s); });
        result.Values[i] = FitHudTimingText(tile.Value, scale,
            [&](double s) { return measure(i, true, s); });
        if (!result.Labels[i].Valid || !result.Values[i].Valid) return {};
    }
    result.Valid = true;
    return result;
}
} // namespace latebrake
