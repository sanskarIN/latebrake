#pragma once

#include "UI/HudTimingRibbon.h"
#include "UI/MenuActionPresentation.h"

namespace latebrake
{
struct MainDestinationCard final
{
    MenuPage Page;
    const char* Title;
    const char* Description;
    MenuActionCaption Open;
};
inline constexpr std::array<MainDestinationCard, MainDestinationCount> MainDestinationCards{{
    {MenuPage::QuickRace, "QUICK RACE", "Circuit or time attack", {"OPEN QUICK RACE", "OPEN RACE"}},
    {MenuPage::Career, "CAREER", "Progress through events", {"OPEN CAREER", "CAREER"}},
    {MenuPage::Championships, "CHAMPIONSHIPS", "Compete in series", {"OPEN SERIES", "SERIES"}},
    {MenuPage::Challenges, "CHALLENGES", "Improve your driving", {"OPEN CHALLENGES", "CHALLENGES"}},
    {MenuPage::Garage, "GARAGE", "Browse your cars", {"OPEN GARAGE", "GARAGE"}},
    {MenuPage::Results, "RACE RESULTS", "Review your attempt", {"OPEN RESULTS", "RESULTS"}},
    {MenuPage::Pause, "PAUSE MENU", "Resume options", {"OPEN PAUSE", "PAUSE"}},
    {MenuPage::Settings, "SETTINGS", "Change speed units", {"OPEN SETTINGS", "SETTINGS"}},
    {MenuPage::Profile, "PROFILE", "Review saved progress", {"OPEN PROFILE", "PROFILE"}},
}};
constexpr const MainDestinationCard* FindMainDestinationCard(MenuPage page) noexcept
{
    const int index = static_cast<int>(page) - static_cast<int>(MenuPage::QuickRace);
    return index >= 0 && index < MainDestinationCount &&
        MainDestinationCards[static_cast<std::size_t>(index)].Page == page
        ? &MainDestinationCards[static_cast<std::size_t>(index)] : nullptr;
}
constexpr bool MainDestinationCardsComplete() noexcept
{
    for (int i = 0; i < MainDestinationCount; ++i)
    {
        const auto& card = MainDestinationCards[static_cast<std::size_t>(i)];
        if (card.Page != MainDestinationAt(i) || !card.Title[0] ||
            !card.Description[0] || !card.Open.Full[0] || !card.Open.Compact[0])
            return false;
    }
    return true;
}
static_assert(MainDestinationCardsComplete());

struct MainDestinationTile final
{
    HudTimingRect Background{};
    HudTimingRect Title{};
    HudTimingRect Description{};
    HudTimingRect FocusRail{};
};
struct MainDestinationGrid final
{
    bool Valid = false;
    int Columns = 0;
    int ReservedRows = 0;
    double NextY = 0.0;
    HudTimingRect Lane{};
    std::array<MainDestinationTile, MainDestinationCount> Tiles{};
};
inline bool MainGridOverlap(HudTimingRect a, HudTimingRect b) noexcept
{
    return a.X < b.X + b.Width && a.X + a.Width > b.X &&
           a.Y < b.Y + b.Height && a.Y + a.Height > b.Y;
}
inline bool ValidMainDestinationGrid(const MainDestinationGrid& grid) noexcept
{
    if (!grid.Valid || !ValidHudTimingRect(grid.Lane) ||
        (grid.Columns != 2 && grid.Columns != 3) || grid.ReservedRows <= 0 ||
        grid.ReservedRows > 90 || !std::isfinite(grid.NextY) ||
        grid.NextY <= grid.Lane.Y + grid.Lane.Height) return false;
    for (std::size_t i = 0; i < grid.Tiles.size(); ++i)
    {
        const auto& tile = grid.Tiles[i];
        if (!ContainsHudTimingRect(grid.Lane, tile.Background) ||
            tile.Background.Width < 108.0 || tile.Background.Height < 44.0 ||
            !ContainsHudTimingRect(tile.Background, tile.Title) ||
            !ContainsHudTimingRect(tile.Background, tile.Description) ||
            !ContainsHudTimingRect(tile.Background, tile.FocusRail) ||
            MainGridOverlap(tile.Title, tile.Description) ||
            MainGridOverlap(tile.FocusRail, tile.Title) ||
            MainGridOverlap(tile.FocusRail, tile.Description)) return false;
        for (std::size_t j = 0; j < i; ++j)
            if (MainGridOverlap(tile.Background, grid.Tiles[j].Background)) return false;
    }
    return true;
}
// Visual-only cards, not pointer targets. Navigation uses Browse + Open.
// Reserve integral menu rows and retain a separate row for the text hint.
inline MainDestinationGrid CalculateMainDestinationGrid(double width, double height,
    double x, double y, double safeWidth, double step, double scale,
    int remainingRows, double overflowY, bool touch, bool compact) noexcept
{
    if (touch || compact || !std::isfinite(width) || !std::isfinite(height) ||
        width < 900.0 || height < 600.0 || width > 20000.0 || height > 20000.0 ||
        !std::isfinite(safeWidth) || safeWidth <= 0.0 ||
        !std::isfinite(step) || step < 16.0 || step > 40.0 ||
        !std::isfinite(scale) || scale < 0.6 || scale > 1.2 ||
        !std::isfinite(overflowY) || overflowY >= height ||
        remainingRows < 2 || remainingRows > 90) return {};
    const double gap = 8.0 * scale;
    const double laneWidth = std::min(safeWidth, 840.0 * scale);
    const double tileHeight = std::max(44.0, 60.0 * scale);
    for (const int columns : {3, 2})
    {
        const int rows = (MainDestinationCount + columns - 1) / columns;
        const double tileWidth = (laneWidth - (columns - 1) * gap) / columns;
        if (tileWidth < std::max(108.0, 156.0 * scale)) continue;
        const double gridHeight = rows * tileHeight + (rows - 1) * gap;
        const double reserve = std::ceil((gridHeight + gap) / step);
        if (!std::isfinite(reserve) || reserve < 1.0 || reserve >= remainingRows) continue;
        MainDestinationGrid out;
        out.Columns = columns;
        out.ReservedRows = static_cast<int>(reserve);
        out.NextY = y + reserve * step;
        out.Lane = {x, y, laneWidth, gridHeight};
        if (!ContainsHudTimingRect({0, 0, width, height}, out.Lane) ||
            !std::isfinite(out.NextY) || out.NextY + 1.25 * step > overflowY) continue;
        for (int i = 0; i < MainDestinationCount; ++i)
        {
            auto& tile = out.Tiles[static_cast<std::size_t>(i)];
            const double tx = x + (i % columns) * (tileWidth + gap);
            const double ty = y + (i / columns) * (tileHeight + gap);
            const double w = i % columns == columns - 1 ? x + laneWidth - tx : tileWidth;
            const double inset = 8.0 * scale;
            tile.Background = {tx, ty, w, tileHeight};
            tile.FocusRail = {tx, ty, 3.0 * scale, tileHeight};
            tile.Title = {tx + inset, ty + 3.0 * scale, w - 2.0 * inset, tileHeight * 0.45};
            tile.Description = {tx + inset, ty + tileHeight * 0.53,
                w - 2.0 * inset, tileHeight * 0.47 - 3.0 * scale};
        }
        out.Valid = true;
        if (ValidMainDestinationGrid(out)) return out;
    }
    return {};
}
struct MainDestinationGridText final
{
    bool Valid = false;
    std::array<HudTimingTextPlacement, MainDestinationCount> Titles{};
    std::array<HudTimingTextPlacement, MainDestinationCount> Descriptions{};
};
// Transactional rendering: do not replace the text fallback if even one
// destination is missing or unreadable. Measure actual glyphs, not lengths.
template<typename Measure>
MainDestinationGridText MeasureMainDestinationGrid(const MainDestinationGrid& grid,
    double scale, Measure&& measure)
{
    if (!ValidMainDestinationGrid(grid) || !std::isfinite(scale) ||
        scale < 0.6 || scale > 1.2) return {};
    MainDestinationGridText out;
    for (std::size_t i = 0; i < grid.Tiles.size(); ++i)
    {
        out.Titles[i] = FitHudTimingText(grid.Tiles[i].Title, scale,
            [&](double s) { return measure(i, false, s); });
        out.Descriptions[i] = FitHudTimingText(grid.Tiles[i].Description,
            std::max(0.6, 0.82 * scale), [&](double s) { return measure(i, true, s); });
        if (!out.Titles[i].Valid || !out.Descriptions[i].Valid) return {};
    }
    out.Valid = true;
    return out;
}
} // namespace latebrake
