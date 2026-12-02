#include "UI/MenuActionPresentation.h"
#include "UI/HudButtonCaptionFit.h"

#include <cstdlib>
#include <iostream>
#include <limits>
#include <string_view>

namespace
{
void Check(bool condition, const char* message)
{
    if (!condition)
    {
        std::cerr << "Menu action presentation: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}
}

int main()
{
    using namespace latebrake;
    using namespace std::literals;
    struct Expected final
    {
        MenuPage Page;
        std::string_view Full;
        std::string_view Compact;
        bool Action;
    };
    constexpr Expected cases[] = {
        {MenuPage::Main, "QUICK RACE", "RACE", true},
        {MenuPage::QuickRace, "START RACE", "START", true},
        {MenuPage::Career, "START EVENT", "START", true},
        {MenuPage::Championships, "START ROUND", "START", true},
        {MenuPage::Challenges, "START CHALLENGE", "START", true},
        {MenuPage::Garage, "NEXT OWNED CAR", "NEXT CAR", true},
        {MenuPage::Results, "REPLAY RACE", "REPLAY", true},
        {MenuPage::Pause, "RESUME RACE", "RESUME", true},
        {MenuPage::Settings, "SWITCH UNITS", "UNITS", true},
        {MenuPage::Profile, "VIEW ONLY", "INFO", false},
    };
    for (const auto& expected : cases)
    {
        const auto p = DescribeMenuPage(expected.Page);
        Check(p.Page == expected.Page && p.Ordinal == static_cast<int>(expected.Page),
            "displayed ordinal must follow the authoritative page enum");
        Check(p.Primary.Full == expected.Full && p.Primary.Compact == expected.Compact,
            "every full and compact caption describes the existing action");
        Check(p.HasPrimaryAction == expected.Action, "profile remains informational");
        const std::string_view desktop = p.DesktopHint;
        const std::string_view touch = p.TouchHint;
        if (expected.Action)
        {
            Check(desktop.starts_with("ENTER: ") && touch.starts_with("ACTION: "),
                "input hint matches the existing input surface");
            Check(desktop.substr(7) == touch.substr(8), "hints describe the same intent");
        }
        else
        {
            Check(desktop == "PROFILE IS READ ONLY"sv && desktop == touch,
                "informational page never promises a primary action");
        }
        Check(expected.Compact.size() <= expected.Full.size(),
            "compact label must not be longer than full label");
        Check(expected.Compact.size() <= 8, "compact labels remain short for touch");
    }
    // Exhaust the entire underlying enum domain; malformed pages cannot
    // access the table or suggest a gameplay action.
    for (unsigned id = 0; id <= 255; ++id)
    {
        const auto p = DescribeMenuPage(static_cast<MenuPage>(id));
        if (id == 0 || id > static_cast<unsigned>(VisibleMenuPageCount))
            Check(p.Ordinal == 0 && !p.HasPrimaryAction && p.Primary.Full[0] == '\0',
                "invalid/closed page fails closed");
        else
            Check(p.Ordinal == static_cast<int>(id), "valid page retains ordinal");
    }
    // Exercise the actual menu state machine, including repeated wrap,
    // close and reopen. Rendering must always reflect the current page.
    MenuNavigation menu;
    for (int round = 0; round < 1000; ++round)
    {
        menu.Open();
        for (int i = 1; i <= VisibleMenuPageCount; ++i)
        {
            Check(DescribeMenuPage(menu.Current()).Ordinal == i, "forward navigation");
            menu.Next();
        }
        Check(menu.Current() == MenuPage::Main, "forward wrap");
        for (int i = VisibleMenuPageCount; i > 0; --i)
        {
            menu.Previous();
            Check(DescribeMenuPage(menu.Current()).Ordinal == i, "backward navigation");
        }
        menu.Close();
        Check(!DescribeMenuPage(menu.Current()).HasPrimaryAction, "closed page has no action");
    }
    Check(std::string_view(NextMenuCaption.Full) == "NEXT MENU"sv &&
          std::string_view(NextDetailCaption.Full) == "DETAIL DOWN"sv,
          "menu destination and detail scrolling use different labels");
    Check(std::string_view(PreviousMenuCaption.Full) == "PREV MENU"sv &&
          std::string_view(PreviousDetailCaption.Full) == "DETAIL UP"sv,
          "backward actions use different labels");
    // Model font extents deterministically, exercising the existing shared
    // fitting policy with real menu caption data. Native glyphs are not
    // measured by this portable test.
    bool sawShort = false;
    bool sawFull = false;
    constexpr DesktopMenuMouseRect surfaces[] = {
        {103.2, 38.4, 55.2, 24.0}, // 240 x 240 touch activation
        {154.8, 102.4, 82.8, 64.0}, // 360 x 640 portrait
        {275.2, 57.6, 147.2, 36.0}, // 640 x 360 landscape
        {900.0, 150.0, 112.0, 44.0}, // minimum desktop dock
        {1500.0, 170.0, 151.2, 52.8} // large desktop dock
    };
    for (const auto& entry : MenuPagePresentations)
    {
        for (const auto& bounds : surfaces)
        {
            const double preferred = bounds.Width < 100.0 ? 0.6 : 1.0;
            const double hInset = std::min(8.0, bounds.Width * 0.10);
            const double vInset = std::min(4.0, bounds.Height * 0.12);
            const auto measure = [&](bool compact, double scale)
            {
                const std::string_view label = compact
                    ? entry.Primary.Compact : entry.Primary.Full;
                return HudCaptionExtent{static_cast<double>(label.size()) * 9.0 * scale,
                    16.0 * scale};
            };
            const auto fit = FitHudButtonCaption(bounds, preferred, hInset, vInset,
                0.0, std::string_view(entry.Primary.Full) != entry.Primary.Compact, measure);
            Check(fit.Valid, "full or compact semantic caption fits each model surface");
            const auto extent = measure(fit.ShortCaption, fit.Scale);
            Check(fit.X >= bounds.X + hInset && fit.Y >= bounds.Y + vInset &&
                fit.X + extent.Width <= bounds.X + bounds.Width - hInset &&
                fit.Y + extent.Height <= bounds.Y + bounds.Height - vInset,
                "caption remains within the padded input rectangle");
            sawShort = sawShort || fit.ShortCaption;
            sawFull = sawFull || !fit.ShortCaption;
        }
    }
    Check(sawShort && sawFull, "model covers both full and compact caption paths");
    const auto invalidMeasurement = [](bool, double)
    {
        return HudCaptionExtent{std::numeric_limits<double>::quiet_NaN(), 16.0};
    };
    Check(!FitHudButtonCaption(surfaces[0], 0.6, 5.0, 4.0, 0.0, true,
        invalidMeasurement).Valid, "nonfinite glyph extent is not rendered");
    const auto tooLarge = [](bool, double) { return HudCaptionExtent{1000.0, 1000.0}; };
    Check(!FitHudButtonCaption(surfaces[0], 0.6, 5.0, 4.0, 0.0, true,
        tooLarge).Valid, "impossible caption is not rendered across adjacent controls");
    std::cout << "Menu action presentation passed (20,000 navigation transitions; 50 fit scenarios).\n";
    return EXIT_SUCCESS;
}
