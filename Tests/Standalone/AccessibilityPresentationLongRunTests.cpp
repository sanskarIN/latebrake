#include "Accessibility/PresentationRuntime.h"
#include "AccessibilityPresentationTestSupport.h"
#include <iostream>

int main()
{
    using namespace latebrake::accessibility;
    using namespace latebrake::accessibility::test;
    AccessibilityPresentationRuntime runtime;
    auto prefs=DefaultPresentationPreferences();
    prefs.flash.reducedFlash=true;
    Require(runtime.Initialize(prefs,0.0),"initialize");
    for(int i=1;i<=2400;i++)
    {
        PresentationFrameInput frame;
        frame.timestampSeconds=static_cast<double>(i)/120.0;
        frame.viewportWidth=1280;
        frame.viewportHeight=720;
        frame.dpiScale=1.0;
        frame.race=BasicRaceState();
        frame.race.raceSeconds=frame.timestampSeconds;
        frame.race.wrongWay=(i%241)<5;
        frame.race.offTrack=(i%179)<4;
        frame.race.brakeRisk=(i%127)<3;
        frame.race.collisionRisk=(i%311)<3;
        frame.race.inputConnected=(i%503)>2;
        frame.requestedFlashLuminance=(i%2)==0?0.9:0.1;
        const auto out=runtime.Resolve(frame);
        Require(out.valid,"long-run frame");
        Require(out.layout.valid && out.flash.valid,
                "long-run presentation policies");
    }
    Require(runtime.Audit().Size()<=PresentationAudit::Capacity,
            "bounded audit");
    Require(runtime.Audit().Total()>=runtime.Audit().Size(),
            "total no smaller than retained");
    Require(runtime.Captions().Size()<=CaptionTimeline::Capacity,
            "bounded captions");
    Require(runtime.Announcements().Size()<=
            AccessibilityAnnouncementQueue::Capacity,
            "bounded announcements");
    std::cout << "Accessibility presentation long-run tests passed.\n";
}
