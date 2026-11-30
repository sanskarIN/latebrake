#pragma once

#include "Accessibility/PresentationRuntime.h"
#include "Accessibility/ControlProfile.h"

#include <cstdlib>
#include <iostream>

namespace latebrake::accessibility::test
{
inline void Require(bool value, const char* message)
{
    if (!value)
    {
        std::cerr << "Accessibility presentation test failure: "
                  << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

inline ControlProfile DefaultProfileForPrompts()
{
    ControlProfile profile;
    profile.version = CurrentControlProfileVersion;
    profile.revision = 1;
    profile.bindings = DefaultKeyboardBindings();
    return profile;
}

inline PresentationPreferences DefaultPresentationPreferences()
{
    PresentationPreferences preferences;
    preferences.palette = HighContrastPalette(false);
    preferences.cues = {};
    preferences.captions = {};
    preferences.flash = {};
    preferences.readability = {};
    return preferences;
}

inline RaceAccessibilityState BasicRaceState()
{
    RaceAccessibilityState state;
    state.raceSeconds = 10.0;
    state.lap = 1;
    state.totalLaps = 3;
    state.gate = 2;
    state.totalGates = 4;
    state.speedKph = 120.0;
    state.raceActive = true;
    return state;
}
} // namespace latebrake::accessibility::test
