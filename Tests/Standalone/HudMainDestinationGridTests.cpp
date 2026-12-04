#include "UI/HudMainDestinationGrid.h"

#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <random>

namespace
{
using namespace latebrake;
void Check(bool value, const char* message)
{
    if (!value) { std::cerr << message << '\n'; std::exit(EXIT_FAILURE); }
}
HudTimingExtent Measure(std::size_t i, bool description, double scale)
{
    const auto& card = MainDestinationCards[i];
    return {std::strlen(description ? card.Description : card.Title) * 6.0 * scale,
        14.0 * scale};
}
}
int main()
{
    using namespace latebrake;
    MenuNavigation menu;
    Check(menu.MainDestination() == MenuPage::Closed && !menu.BrowseMainDestination(),
        "closed menu cannot browse");
    menu.Open();
    for (int n = 0; n < 30000; ++n)
    {
        Check(menu.Current() == MenuPage::Main, "browse is not page activation");
        Check(menu.MainDestination() == MainDestinationAt(n % MainDestinationCount), "cyclic ordering");
        const auto* card = FindMainDestinationCard(menu.MainDestination());
        Check(card && card->Page == menu.MainDestination(), "caption and destination agree");
        Check(menu.BrowseMainDestination(), "main browse accepted");
    }
    for (int i = 0; i < MainDestinationCount; ++i)
    {
        menu.Open();
        for (int j = 0; j < i; ++j) menu.BrowseMainDestination();
        const auto target = menu.MainDestination();
        menu.Open(target);
        Check(menu.Current() == MainDestinationAt(i), "one activation opens category only");
        Check(menu.MainDestination() == MenuPage::Closed && !menu.BrowseMainDestination(), "outside main no selection");
        menu.Close(); menu.Open();
        Check(menu.MainDestination() == MenuPage::QuickRace, "reopen defaults to quick race");
        menu.BrowseMainDestination(); menu.Next(); menu.Previous();
        Check(menu.Current() == MenuPage::Main && menu.MainDestination() == MenuPage::QuickRace,
            "legacy page navigation still works and resets selection");
    }
    for (int i = 0; i < 256; ++i)
    {
        const auto page = static_cast<MenuPage>(i);
        Check((FindMainDestinationCard(page) != nullptr) == (i >= 2 && i <= 10), "all enum values validated");
    }
    const auto grid = CalculateMainDestinationGrid(1280, 720, 24, 74, 850, 28, 1, 18, 650, false, false);
    Check(grid.Valid && grid.Columns == 3, "desktop uses three columns");
    Check(MeasureMainDestinationGrid(grid, 1, Measure).Valid, "all labels fit");
    const auto narrow = CalculateMainDestinationGrid(900, 600, 18, 56, 340, 20, .72, 22, 550, false, false);
    Check(narrow.Valid && narrow.Columns == 2, "narrow desktop chooses two columns");
    Check(!CalculateMainDestinationGrid(1280,720,24,74,850,28,1,18,650,true,false).Valid, "touch fallback");
    Check(!CalculateMainDestinationGrid(1280,720,24,74,850,28,1,18,650,false,true).Valid, "compact fallback");
    Check(!CalculateMainDestinationGrid(1280,720,24,74,850,28,1,2,650,false,false).Valid, "insufficient rows");
    auto broken = grid;
    broken.Tiles[1].Background = broken.Tiles[0].Background;
    Check(!MeasureMainDestinationGrid(broken, 1, Measure).Valid, "overlapping tile rejected");
    broken = grid;
    broken.Tiles[0].Title.Width = std::numeric_limits<double>::infinity();
    Check(!MeasureMainDestinationGrid(broken, 1, Measure).Valid, "invalid title rejected");
    Check(!MeasureMainDestinationGrid(grid, 1, [](std::size_t i, bool d, double s) {
        return i == 8 && d ? HudTimingExtent{100000, 15} : Measure(i,d,s);
    }).Valid, "one missing label forces full text fallback");
    Check(!MeasureMainDestinationGrid(grid, 1, [](std::size_t, bool, double) {
        return HudTimingExtent{std::numeric_limits<double>::quiet_NaN(), 15};
    }).Valid, "invalid glyph measurement rejected");
    std::mt19937 rng(43521);
    std::uniform_real_distribution<double> width(900, 3840), height(600, 2160), scale(.6,1.2), ratio(.15,.9);
    int accepted = 0;
    for (int i = 0; i < 30000; ++i)
    {
        const double w = width(rng), h = height(rng), s = scale(rng), step = 28*s;
        const double x = 24*s, y = 74*s, safe = (w-x)*ratio(rng), bottom = h-70*s;
        const int rows = std::min(90, std::max(0, static_cast<int>((bottom-y)/step)));
        const auto plan = CalculateMainDestinationGrid(w,h,x,y,safe,step,s,rows,bottom,false,false);
        if (!plan.Valid) continue;
        ++accepted;
        Check(ValidMainDestinationGrid(plan), "valid grid invariant");
        Check(plan.ReservedRows < rows && plan.NextY+1.25*step <= bottom, "reserve fallback row and warning");
        Check(plan.Lane.X+plan.Lane.Width <= x+safe+1e-9, "never covers dock");
        Check(ContainsHudTimingRect({0,0,w,h},plan.Lane), "viewport contained");
        const auto text = MeasureMainDestinationGrid(plan,s,Measure);
        if (text.Valid)
            for (std::size_t j = 0; j < plan.Tiles.size(); ++j)
            {
                const auto& title = text.Titles[j]; const auto& desc = text.Descriptions[j];
                const auto t = Measure(j,false,title.Scale), d = Measure(j,true,desc.Scale);
                Check(ContainsHudTimingRect(plan.Tiles[j].Title,{title.X,title.Y,t.Width,t.Height}), "title fits");
                Check(ContainsHudTimingRect(plan.Tiles[j].Description,{desc.X,desc.Y,d.Width,d.Height}), "description fits");
            }
    }
    Check(accepted > 10000, "random cases cover real valid layouts");
    std::cout << "Main dashboard: 30000 navigation transitions, 30000 geometry cases (" << accepted << " valid) passed\n";
}
