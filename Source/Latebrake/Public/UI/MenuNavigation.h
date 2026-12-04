#pragma once

#include <array>
#include <cstdint>

namespace latebrake
{
enum class MenuPage : std::uint8_t
{
    Closed = 0, Main, QuickRace, Career, Championships, Challenges,
    Garage, Results, Pause, Settings, Profile
};
inline constexpr std::array<const char*, 11> MenuPageNames{{
    "Closed", "Main Menu", "Quick Race", "Career", "Championships",
    "Challenges", "Garage", "Race Results", "Pause Menu",
    "Settings", "Profile Summary"
}};
inline constexpr int MainDestinationCount = 9;
constexpr MenuPage MainDestinationAt(int index) noexcept
{
    return index >= 0 && index < MainDestinationCount
        ? static_cast<MenuPage>(static_cast<int>(MenuPage::QuickRace) + index)
        : MenuPage::Closed;
}
static_assert(MainDestinationAt(MainDestinationCount - 1) == MenuPage::Profile);
constexpr bool IsMainDestination(MenuPage page) noexcept
{
    return page >= MenuPage::QuickRace && page <= MenuPage::Profile;
}
class MenuNavigation final
{
public:
    bool IsOpen() const noexcept { return Page != MenuPage::Closed; }
    MenuPage Current() const noexcept { return Page; }
    const char* Title() const noexcept
    {
        return MenuPageNames[static_cast<std::size_t>(Page)];
    }
    MenuPage MainDestination() const noexcept
    {
        return Page == MenuPage::Main ? MainDestinationAt(MainSelection) : MenuPage::Closed;
    }
    std::uint64_t PresentationRevision() const noexcept { return Revision; }
    void InvalidatePresentation() noexcept
    {
        ++Revision;
        if (Revision == 0) Revision = 1;
    }
    // A rendered-card click can only open a category. No race or purchase
    // authority belongs in this navigation model.
    bool OpenPresentedMainDestination(MenuPage destination, std::uint64_t expectedRevision) noexcept
    {
        if (Page != MenuPage::Main || expectedRevision == 0 || expectedRevision != Revision ||
            !IsMainDestination(destination)) return false;
        Open(destination);
        return true;
    }
    bool BrowseMainDestination() noexcept
    {
        if (Page != MenuPage::Main) return false;
        MainSelection = (MainSelection + 1) % MainDestinationCount;
        InvalidatePresentation();
        return true;
    }
    void Open(MenuPage page = MenuPage::Main) noexcept
    {
        MainSelection = 0;
        InvalidatePresentation();
        const int id = static_cast<int>(page);
        Page = id <= 0 || id >= static_cast<int>(MenuPageNames.size())
            ? MenuPage::Main : page;
    }
    void Close() noexcept
    {
        Page = MenuPage::Closed;
        MainSelection = 0;
        InvalidatePresentation();
    }
    void Toggle() noexcept
    {
        if (IsOpen()) Close();
        else Open();
    }
    void Next() noexcept
    {
        if (!IsOpen()) return;
        const int id = static_cast<int>(Page);
        Page = static_cast<MenuPage>(id >= 10 ? 1 : id + 1);
        MainSelection = 0;
        InvalidatePresentation();
    }
    void Previous() noexcept
    {
        if (!IsOpen()) return;
        const int id = static_cast<int>(Page);
        Page = static_cast<MenuPage>(id <= 1 ? 10 : id - 1);
        MainSelection = 0;
        InvalidatePresentation();
    }
private:
    MenuPage Page = MenuPage::Closed;
    int MainSelection = 0;
    std::uint64_t Revision = 1;
};
} // namespace latebrake
