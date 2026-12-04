#pragma once

#include "Garage/GarageState.h"
#include "UI/HudTimingRibbon.h"

namespace latebrake
{
// Read-only catalogue. The current GarageState remains the sole authority
// for ownership, the next sequential Q offer, and selection. No purchase
// or persistence operation is performed by this module.
enum class GarageOverviewStatus : std::uint8_t
{
    Equipped, Owned, NextAffordable, NextNeedsCredits, LaterLocked
};
struct GarageOverviewCard final
{
    int Id = -1;
    const char* Name = "";
    GarageOverviewStatus Status = GarageOverviewStatus::LaterLocked;
    int NextOfferCost = 0;
    int NextOfferShort = 0;
    double CabinLength = 1.0;
    double CabinHeight = 1.0;
};
struct GarageOverview final
{
    bool Valid = false;
    int Equipped = -1;
    int OwnedCount = 0;
    int NextUnlock = -1;
    int Credits = 0;
    std::array<GarageOverviewCard, VehicleCount> Cars{};
};
inline GarageOverview ReadGarageOverview(GarageSnapshot snapshot) noexcept
{
    // The same normalization used by the existing catalogue and SaveGame.
    GarageState state;
    state.Load(snapshot);
    GarageOverview out;
    out.Equipped = state.SelectedVehicle();
    out.NextUnlock = state.NextLockedVehicle();
    out.Credits = state.Credits();
    for (int id = 0; id < VehicleCount; ++id)
    {
        const auto spec = GarageState::Definition(id);
        auto& card = out.Cars[static_cast<std::size_t>(id)];
        card.Id = id; card.Name = spec.Name;
        card.CabinLength = spec.CabinLength; card.CabinHeight = spec.CabinHeight;
        if (state.Owns(id))
        {
            ++out.OwnedCount;
            card.Status = id == out.Equipped ? GarageOverviewStatus::Equipped : GarageOverviewStatus::Owned;
        }
        else if (id == out.NextUnlock)
        {
            card.NextOfferCost = spec.UnlockCost;
            card.NextOfferShort = std::max(0, spec.UnlockCost - state.Credits());
            card.Status = state.CanUnlock(id) ? GarageOverviewStatus::NextAffordable : GarageOverviewStatus::NextNeedsCredits;
        }
        // Later cars deliberately have no Q offer, even when the individual
        // sticker price is affordable. The text catalogue retains the full
        // sequential unlock route and exact cumulative credit requirement.
    }
    out.Valid = true;
    return out;
}
inline const char* GarageOverviewStatusText(GarageOverviewStatus status) noexcept
{
    switch (status)
    {
    case GarageOverviewStatus::Equipped: return "EQUIPPED";
    case GarageOverviewStatus::Owned: return "OWNED";
    case GarageOverviewStatus::NextAffordable: return "NEXT Q OFFER";
    case GarageOverviewStatus::NextNeedsCredits: return "NEXT Q / LOCKED";
    case GarageOverviewStatus::LaterLocked: return "LOCKED";
    default: return "UNAVAILABLE";
    }
}
struct GarageOverviewTile final
{
    HudTimingRect Background{}, Title{}, Schematic{}, Status{}, Hint{}, Rail{};
};
struct GarageOverviewLayout final
{
    bool Valid = false;
    int Columns = 0, ReservedRows = 0;
    double NextY = 0.0;
    HudTimingRect Lane{};
    std::array<GarageOverviewTile, VehicleCount> Tiles{};
};
inline bool GarageOverviewOverlap(HudTimingRect a, HudTimingRect b) noexcept
{
    return a.X < b.X + b.Width && a.X + a.Width > b.X &&
        a.Y < b.Y + b.Height && a.Y + a.Height > b.Y;
}
inline bool ValidGarageOverviewLayout(const GarageOverviewLayout& p) noexcept
{
    if (!p.Valid || !ValidHudTimingRect(p.Lane) || (p.Columns != 2 && p.Columns != 3) ||
        p.ReservedRows <= 0 || p.ReservedRows > 90 || !std::isfinite(p.NextY) ||
        p.NextY <= p.Lane.Y + p.Lane.Height) return false;
    for (std::size_t i = 0; i < p.Tiles.size(); ++i)
    {
        const auto& tile = p.Tiles[i];
        if (!ContainsHudTimingRect(p.Lane, tile.Background) || tile.Background.Width < 112 ||
            tile.Background.Height < 80) return false;
        const std::array parts{tile.Title, tile.Schematic, tile.Status, tile.Hint, tile.Rail};
        for (std::size_t j = 0; j < parts.size(); ++j)
        {
            if (!ContainsHudTimingRect(tile.Background, parts[j])) return false;
            for (std::size_t k = 0; k < j; ++k)
                if (GarageOverviewOverlap(parts[j], parts[k])) return false;
        }
        for (std::size_t j = 0; j < i; ++j)
            if (GarageOverviewOverlap(tile.Background, p.Tiles[j].Background)) return false;
    }
    return true;
}
inline constexpr int GarageOverviewMinimumDetailRows = 7;
inline GarageOverviewLayout CalculateGarageOverviewLayout(double width, double height,
    double x, double y, double safeWidth, double step, double scale, int remainingRows,
    double overflowY, bool touch, bool compact) noexcept
{
    if (touch || compact || !std::isfinite(width) || !std::isfinite(height) ||
        width < 900 || height < 600 || width > 20000 || height > 20000 ||
        !std::isfinite(safeWidth) || safeWidth <= 0 || !std::isfinite(step) || step < 16 || step > 40 ||
        !std::isfinite(scale) || scale < .6 || scale > 1.2 || !std::isfinite(overflowY) ||
        overflowY >= height || remainingRows > 90 || remainingRows <= GarageOverviewMinimumDetailRows)
        return {};
    const double gap = 8 * scale, laneWidth = std::min(safeWidth, 840 * scale);
    const double tileHeight = std::max(80.0, 100 * scale);
    for (int columns : {3, 2})
    {
        const int rows = (VehicleCount + columns - 1) / columns;
        const double tileWidth = (laneWidth - (columns - 1) * gap) / columns;
        if (tileWidth < std::max(112.0, 156 * scale)) continue;
        const double gridHeight = rows * tileHeight + (rows - 1) * gap;
        const double reserve = std::ceil((gridHeight + gap) / step);
        if (!std::isfinite(reserve) || reserve < 1 || reserve > remainingRows - GarageOverviewMinimumDetailRows)
            continue;
        GarageOverviewLayout out;
        out.Columns = columns; out.ReservedRows = static_cast<int>(reserve);
        out.NextY = y + reserve * step; out.Lane = {x, y, laneWidth, gridHeight};
        if (!ContainsHudTimingRect({0,0,width,height}, out.Lane) || !std::isfinite(out.NextY) ||
            out.NextY + (GarageOverviewMinimumDetailRows + .25) * step > overflowY) continue;
        for (int id = 0; id < VehicleCount; ++id)
        {
            auto& t = out.Tiles[static_cast<std::size_t>(id)];
            const double tx = x + (id % columns) * (tileWidth + gap);
            const double ty = y + (id / columns) * (tileHeight + gap);
            const double w = id % columns == columns - 1 ? x + laneWidth - tx : tileWidth;
            const double inset = 8 * scale, inner = w - 2 * inset;
            t.Background = {tx, ty, w, tileHeight};
            t.Rail = {tx, ty, 3 * scale, tileHeight};
            t.Title = {tx + inset, ty + tileHeight * .025, inner, tileHeight * .19};
            t.Schematic = {tx + inset, ty + tileHeight * .24, inner, tileHeight * .31};
            t.Status = {tx + inset, ty + tileHeight * .57, inner, tileHeight * .18};
            t.Hint = {tx + inset, ty + tileHeight * .77, inner, tileHeight * .20};
        }
        out.Valid = true;
        if (ValidGarageOverviewLayout(out)) return out;
    }
    return {};
}
// A neutral, deliberately schematic side profile. No actual vehicle mesh,
// paint preview, physical geometry, or collision shape is implied.
struct GarageOverviewSchematic final
{
    bool Valid = false;
    HudTimingRect Body{}, Cabin{}, FrontWheel{}, RearWheel{};
};
inline GarageOverviewSchematic BuildGarageOverviewSchematic(HudTimingRect bounds,
    double cabinLength, double cabinHeight) noexcept
{
    if (!ValidHudTimingRect(bounds) || !std::isfinite(cabinLength) ||
        !std::isfinite(cabinHeight) || cabinLength < .7 || cabinLength > 1.4 ||
        cabinHeight < .7 || cabinHeight > 1.4) return {};
    const double w = std::min(bounds.Width * .85, bounds.Height * 4.2);
    const double h = bounds.Height, x = bounds.X + (bounds.Width - w) * .5, y = bounds.Y;
    const double cabinW = w * .31 * cabinLength, cabinH = h * .27 * cabinHeight;
    const double wheel = std::min(w * .12, h * .30);
    GarageOverviewSchematic out;
    out.Body = {x, y + h * .37, w, h * .43};
    out.Cabin = {x + w * .52 - cabinW * .5, y + h * .39 - cabinH, cabinW, cabinH};
    out.FrontWheel = {x + w * .77 - wheel * .5, y + h * .93 - wheel, wheel, wheel};
    out.RearWheel = {x + w * .22 - wheel * .5, y + h * .93 - wheel, wheel, wheel};
    for (const auto& r : {out.Body,out.Cabin,out.FrontWheel,out.RearWheel})
        if (!ContainsHudTimingRect(bounds,r)) return {};
    out.Valid = true;
    return out;
}
struct GarageOverviewText final
{
    bool Valid = false;
    std::array<std::array<HudTimingTextPlacement,3>,VehicleCount> Fields{};
};
template<typename Measure>
GarageOverviewText MeasureGarageOverview(const GarageOverviewLayout& layout,
    double scale, Measure&& measure)
{
    if (!ValidGarageOverviewLayout(layout) || !std::isfinite(scale) || scale < .6 || scale > 1.2)
        return {};
    GarageOverviewText out;
    for (std::size_t i = 0; i < layout.Tiles.size(); ++i)
    {
        const auto& tile = layout.Tiles[i];
        const std::array bounds{tile.Title,tile.Status,tile.Hint};
        for (std::size_t field = 0; field < bounds.size(); ++field)
        {
            out.Fields[i][field] = FitHudTimingText(bounds[field], std::max(.6, (field == 0 ? 1.0 : .82)*scale),
                [&](double s) { return measure(i,field,s); });
            if (!out.Fields[i][field].Valid) return {};
        }
    }
    out.Valid = true;
    return out;
}
} // namespace latebrake
