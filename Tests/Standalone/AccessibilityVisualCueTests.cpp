#include "Accessibility/VisualCuePolicy.h"
#include "AccessibilityPresentationTestSupport.h"
#include <iostream>

int main()
{
    using namespace latebrake::accessibility;
    using namespace latebrake::accessibility::test;
    auto cue=DescribeCue(CueKind::WrongWay);
    Require(cue.Valid() && cue.safetyRelevant, "wrong-way cue");
    CuePreferences p;
    p.text=false; p.icon=false; p.color=true; p.haptic=false;
    p.audioCaption=false; p.requireRedundancy=true;
    const auto route=RouteCue(cue,p,false,false);
    Require(route.valid && route.showText,
            "safety cue gains a non-color channel");
    Require(route.activeChannels>=2,"two safety channels");
    const auto record=DescribeCue(CueKind::Record);
    const auto recordRoute=RouteCue(record,p,false,false);
    Require(recordRoute.valid && recordRoute.showColor &&
            !recordRoute.showText && !recordRoute.showIcon,
            "non-safety cue respects choice");
    Require(!RouteCue({},p,false,false).valid,"invalid cue");
    std::cout << "Accessibility visual cue tests passed.\n";
}
