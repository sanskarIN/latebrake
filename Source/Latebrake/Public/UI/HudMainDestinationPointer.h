#pragma once

#include "UI/HudMainDestinationGrid.h"

namespace latebrake
{
// A receipt of the LAST completely drawn main dashboard, not a guessed
// layout calculated independently during a click. A zero revision cannot
// authorize even a navigation-only action.
struct MainDestinationPresentation final
{
    bool Valid = false;
    double Width = 0.0, Height = 0.0;
    std::uint64_t Revision = 0;
    MainDestinationGrid Grid{};
};
inline MainDestinationPresentation RecordMainDestinationPresentation(
    const MainDestinationGrid& grid, double width, double height,
    std::uint64_t revision) noexcept
{
    if (!revision || !ValidMainDestinationGrid(grid) ||
        !ContainsHudTimingRect({0,0,width,height},grid.Lane)) return {};
    return {true,width,height,revision,grid};
}
struct MainDestinationClick final
{
    bool Consumed = false;
    MenuPage Destination = MenuPage::Closed;
    std::uint64_t Revision = 0;
};
inline bool ContainsMainDestinationPoint(HudTimingRect r,double x,double y) noexcept
{
    return ValidHudTimingRect(r) && std::isfinite(x) && std::isfinite(y) &&
        x >= r.X && x < r.X+r.Width && y >= r.Y && y < r.Y+r.Height;
}
inline MainDestinationClick HitPresentedMainDestination(
    const MainDestinationPresentation& shown, MenuPage page,
    std::uint64_t currentRevision, double width, double height,
    bool localDriver, bool focusSuspended, double x,double y) noexcept
{
    if (!shown.Valid || !ContainsMainDestinationPoint(shown.Grid.Lane,x,y)) return {};
    // Consume stale card-region clicks instead of delegating to a newly
    // appeared dock or another action. Gaps also have no click authority.
    if (page != MenuPage::Main || !localDriver || focusSuspended ||
        !currentRevision || shown.Revision != currentRevision ||
        width != shown.Width || height != shown.Height ||
        !ValidMainDestinationGrid(shown.Grid) ||
        !ContainsHudTimingRect({0,0,width,height},shown.Grid.Lane))
        return {true,MenuPage::Closed,0};
    for (std::size_t i=0;i<shown.Grid.Tiles.size();++i)
    {
        if (!ContainsMainDestinationPoint(shown.Grid.Tiles[i].Background,x,y)) continue;
        return {true,MainDestinationAt(static_cast<int>(i)),shown.Revision};
    }
    return {true,MenuPage::Closed,0};
}
} // namespace latebrake
