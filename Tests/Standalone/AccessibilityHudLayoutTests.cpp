#include "Accessibility/HudAccessibilityLayout.h"
#include "AccessibilityPresentationTestSupport.h"
#include <iostream>

int main()
{
    using namespace latebrake::accessibility;
    using namespace latebrake::accessibility::test;
    ReadabilityPreferences prefs;
    const auto wide=BuildHudAccessibilityPlan(
        prefs,1920,1080,1.0,true,true);
    Require(wide.valid && !wide.compact,"wide layout");
    Require(wide.regions[2].visible && wide.regions[3].visible,
            "captions and prompts visible");
    prefs.textScale=TextScalePreset::ExtraLarge;
    const auto compact=BuildHudAccessibilityPlan(
        prefs,960,540,1.0,true,true);
    Require(compact.valid && compact.compact,"large-text compact layout");
    Require(!compact.regions[4].visible,
            "secondary telemetry hidden in compact mode");
    Require(!BuildHudAccessibilityPlan(
        prefs,300,200,1.0,true,true).valid,
        "small viewport rejected");
    std::cout << "Accessibility HUD layout tests passed.\n";
}
