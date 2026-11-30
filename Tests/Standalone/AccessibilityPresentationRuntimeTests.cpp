#include "Accessibility/PresentationRuntime.h"
#include "AccessibilityPresentationTestSupport.h"
#include <array>
#include <iostream>

int main()
{
    using namespace latebrake::accessibility;
    using namespace latebrake::accessibility::test;
    AccessibilityPresentationRuntime runtime;
    auto prefs=DefaultPresentationPreferences();
    Require(runtime.Initialize(prefs,0.0),"initialize");
    PresentationFrameInput frame;
    frame.timestampSeconds=1.0;
    frame.viewportWidth=1920;
    frame.viewportHeight=1080;
    frame.dpiScale=1.0;
    frame.safeInsetPixels=24.0;
    frame.race=BasicRaceState();
    frame.race.wrongWay=true;
    frame.race.collisionRisk=true;
    frame.requestedFlashLuminance=0.2;
    frame.hapticsAvailable=true;
    auto output=runtime.Resolve(frame);
    Require(output.valid && output.routedSafetyCues==2,
            "two safety cues routed");
    Require(output.paletteContrastQualified,
            "high contrast palette");
    Require(runtime.Captions().Size()>=2,
            "captions created");
    Require(runtime.Announcements().Size()>=2,
            "announcements created");
    frame.timestampSeconds=0.5;
    Require(!runtime.Resolve(frame).valid,"time regression denied");
    Require(runtime.Audit().Count(
        PresentationAuditKind::InvalidFrame)>=1,
        "invalid frame audited");
    std::cout << "Accessibility presentation runtime tests passed.\n";
}
