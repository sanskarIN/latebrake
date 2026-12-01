#include "InputControlTestFixtures.h"
#include "Input/ControlProfileLibrary.h"
#include "UI/AccessibilityFocusNavigation.h"

#include <array>
#include <cstdlib>
#include <iostream>

namespace
{
using namespace latebrake;
using namespace input_test;

void Require(bool value, const char* message)
{
    if (!value)
    {
        std::cerr << "InputProfileLibraryFocus: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void ProfileLibrary()
{
    ControlProfileLibrary library;
    auto first = Profile(1, "First");
    auto second = Profile(2, "Second");
    Require(library.Insert(first), "insert first");
    Require(library.Insert(second), "insert second");
    Require(library.Size() == 2, "library size");
    Require(library.ActiveProfileId() == 1, "first auto active");
    Require(!library.Insert(first), "duplicate id denied");
    Require(!library.Erase(1), "active profile cannot erase");
    Require(library.Select(2), "select second");
    Require(library.Active()->Name() == "Second", "selected read");

    auto revised = second;
    revised.SetName("Second revised");
    revised.BumpRevision();
    Require(!library.Update(revised, 999), "wrong expected revision");
    Require(library.Update(revised, second.Revision),
            "revision-guarded update");
    Require(library.Active()->Name() == "Second revised",
            "updated active profile");
    Require(library.Erase(1), "inactive first erased");
    Require(library.Size() == 1, "erase shrinks");
    Require(library.Find(1) == nullptr, "erased profile absent");
}

void FocusNavigation()
{
    AccessibilityFocusNavigator focus;
    const std::array<AccessibleFocusItem, 6> items{{
        {10, true, true, false},
        {20, false, true, false},
        {30, true, false, false},
        {40, true, true, true},
        {50, true, true, false},
        {60, false, false, false},
    }};
    Require(focus.SetItems(items.data(), items.size()),
            "set focus items");
    auto readout = focus.Readout();
    Require(readout.HasFocus && readout.FocusedId == 10 &&
            readout.FocusableCount == 3,
            "first focusable selected");
    Require(focus.Next() && focus.Readout().FocusedId == 40,
            "disabled and hidden skipped forward");
    Require(focus.Next() && focus.Readout().FocusedId == 50,
            "next focus");
    Require(focus.Next() && focus.Readout().FocusedId == 10,
            "wrap forward");
    Require(focus.Previous() && focus.Readout().FocusedId == 50,
            "wrap backward");
    Require(focus.FocusId(40), "focus destructive item by id");
    Require(!focus.FocusId(20), "disabled item cannot focus");

    auto changed = items;
    changed[3].Visible = false;
    Require(focus.SetItems(changed.data(), changed.size()),
            "replace item set");
    Require(focus.Readout().FocusedId == 10,
            "hidden old focus falls back to first");

    std::array<AccessibleFocusItem, 2> duplicate{{
        {1, true, true, false},
        {1, true, true, false},
    }};
    Require(!focus.SetItems(duplicate.data(), duplicate.size()),
            "duplicate stable ids denied");
}

void Capacity()
{
    ControlProfileLibrary library;
    for (std::uint64_t id = 1; id <= MaximumControlProfiles; ++id)
    {
        Require(library.Insert(Profile(id, "Capacity")),
                "capacity insert");
    }
    Require(!library.Insert(Profile(99, "Overflow")),
            "library capacity bounded");
}
} // namespace

int main()
{
    ProfileLibrary();
    FocusNavigation();
    Capacity();
    std::cout << "Profile library and focus tests passed.\n";
    return EXIT_SUCCESS;
}
