#include "UI/MenuNavigation.h"
#include <cstdlib>
#include <iostream>
#include <string>

static void Check(bool ok, const char* what)
{
    if (!ok) { std::cerr << "Menu FAIL: " << what << '\n'; std::exit(1); }
}
int main()
{
    using namespace latebrake;
    MenuNavigation menu;
    Check(!menu.IsOpen() && menu.Current() == MenuPage::Closed, "starts closed");
    const auto closedRevision = menu.Revision();
    menu.Next();
    Check(!menu.IsOpen() && menu.Revision() == closedRevision,
          "disabled navigation cannot open or invalidate itself");
    menu.Toggle();
    Check(menu.Current() == MenuPage::Main, "toggle opens main");
    const auto firstMain = menu.Revision();
    menu.Open(MenuPage::Main);
    Check(menu.Revision() == firstMain, "same-page no-op preserves active hits");
    menu.Next();
    Check(menu.Current() == MenuPage::QuickRace, "next page");
    menu.Previous();
    Check(menu.Current() == MenuPage::Main, "previous page");
    menu.Previous();
    Check(menu.Current() == MenuPage::Profile, "previous wraps");
    Check(std::string(menu.Title()) == "Profile Summary", "title matches menu data");
    menu.Next();
    Check(menu.Current() == MenuPage::Main, "next wraps");
    Check(menu.Revision() != firstMain && menu.Revision() != 0,
          "back on same page cannot revive stale presentation");
    const auto beforeFocusLoss = menu.Revision();
    menu.InvalidatePresentation();
    Check(menu.Current() == MenuPage::Main && menu.Revision() != beforeFocusLoss,
          "focus loss invalidates without moving page");
    menu.Open(MenuPage::Settings);
    Check(menu.Current() == MenuPage::Settings, "settings directly accessible");
    menu.Close();
    Check(!menu.IsOpen(), "close neutral");
    menu.Open(static_cast<MenuPage>(254));
    Check(menu.Current() == MenuPage::Main, "invalid page fails closed to main");
    menu.Toggle();
    Check(!menu.IsOpen(), "toggle closes");
    std::cout << "Menu navigation passed.\n";
    return 0;
}
