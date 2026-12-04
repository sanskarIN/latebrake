#pragma once

#include "UI/MenuNavigation.h"

#include <array>
#include <cstddef>

namespace latebrake
{
// Presentation only. These captions describe the existing MenuActivate
// intent, not permission to start, spend, save or resume a race.
struct MenuActionCaption final
{
    const char* Full = "";
    const char* Compact = "";
};

struct MenuPagePresentation final
{
    MenuPage Page = MenuPage::Closed;
    MenuActionCaption Primary{};
    const char* DesktopHint = "";
    const char* TouchHint = "";
    bool HasPrimaryAction = false;
    int Ordinal = 0;
};

inline constexpr int VisibleMenuPageCount =
    static_cast<int>(MenuPageNames.size()) - 1;

// Full and compact labels retain the same meaning. In particular, the
// Profile screen is informational: neither label suggests a transaction.
inline constexpr std::array<MenuPagePresentation, VisibleMenuPageCount>
    MenuPagePresentations{{
    {MenuPage::Main, {"QUICK RACE", "RACE"},
        "ENTER: QUICK RACE", "ACTION: QUICK RACE", true, 1},
    {MenuPage::QuickRace, {"START RACE", "START"},
        "ENTER: START RACE", "ACTION: START RACE", true, 2},
    {MenuPage::Career, {"START EVENT", "START"},
        "ENTER: START EVENT", "ACTION: START EVENT", true, 3},
    {MenuPage::Championships, {"START ROUND", "START"},
        "ENTER: START ROUND", "ACTION: START ROUND", true, 4},
    {MenuPage::Challenges, {"START CHALLENGE", "START"},
        "ENTER: START CHALLENGE", "ACTION: START CHALLENGE", true, 5},
    {MenuPage::Garage, {"NEXT OWNED CAR", "NEXT CAR"},
        "ENTER: NEXT OWNED CAR", "ACTION: NEXT OWNED CAR", true, 6},
    {MenuPage::Results, {"REPLAY RACE", "REPLAY"},
        "ENTER: REPLAY RACE", "ACTION: REPLAY RACE", true, 7},
    {MenuPage::Pause, {"RESUME RACE", "RESUME"},
        "ENTER: RESUME RACE", "ACTION: RESUME RACE", true, 8},
    {MenuPage::Settings, {"SWITCH UNITS", "UNITS"},
        "ENTER: SWITCH SPEED UNITS", "ACTION: SWITCH SPEED UNITS", true, 9},
    {MenuPage::Profile, {"VIEW ONLY", "INFO"},
        "PROFILE IS READ ONLY", "PROFILE IS READ ONLY", false, 10}
}};

constexpr MenuPagePresentation DescribeMenuPage(MenuPage page) noexcept
{
    const int ordinal = static_cast<int>(page);
    if (ordinal <= 0 || ordinal > VisibleMenuPageCount)
        return {};
    const auto& presentation =
        MenuPagePresentations[static_cast<std::size_t>(ordinal - 1)];
    return presentation.Page == page ? presentation : MenuPagePresentation{};
}

// Keep the two navigation concepts distinct, even on narrow displays.
// Labels correspond to the existing desktop dock and touch hit regions.
inline constexpr MenuActionCaption PreviousMenuCaption{"PREV MENU", "PREV"};
inline constexpr MenuActionCaption NextMenuCaption{"NEXT MENU", "NEXT"};
inline constexpr MenuActionCaption PreviousDetailCaption{"DETAIL UP", "UP"};
inline constexpr MenuActionCaption NextDetailCaption{"DETAIL DOWN", "DOWN"};
inline constexpr MenuActionCaption CloseMenuCaption{"CLOSE", "CLOSE"};
inline constexpr MenuActionCaption BrowseMenuCaption{"BROWSE", "BROWSE"};

constexpr bool MenuPresentationTableComplete() noexcept
{
    for (std::size_t i = 0; i < MenuPagePresentations.size(); ++i)
    {
        const auto& p = MenuPagePresentations[i];
        if (static_cast<int>(p.Page) != static_cast<int>(i) + 1 ||
            p.Ordinal != static_cast<int>(i) + 1 ||
            p.Primary.Full[0] == '\0' || p.Primary.Compact[0] == '\0' ||
            p.DesktopHint[0] == '\0' || p.TouchHint[0] == '\0' ||
            p.HasPrimaryAction != (p.Page != MenuPage::Profile))
            return false;
    }
    return true;
}
static_assert(MenuPresentationTableComplete());
} // namespace latebrake
