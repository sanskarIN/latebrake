#include "Accessibility/OneHandOverlay.h"
#include "AccessibilityPresentationTestSupport.h"
#include <iostream>

int main()
{
    using namespace latebrake::accessibility;
    using namespace latebrake::accessibility::test;
    TouchAccessibilityPreferences p;
    p.handedness=TouchHandedness::RightDominant;
    auto plan=BuildOneHandOverlay(p,1920,1080,1.0);
    Require(plan.valid && plan.count==6,"right one-hand overlay");
    Require(OverlayControlAt(plan,
        plan.controls[0].x+1,plan.controls[0].y+1)!=nullptr,
        "hit target");
    p.handedness=TouchHandedness::LeftDominant;
    auto left=BuildOneHandOverlay(p,1920,1080,1.0);
    Require(left.valid && left.controls[0].x<plan.controls[0].x,
            "left handed mirrored");
    Require(!BuildOneHandOverlay(p,200,100,1.0).valid,
            "small viewport rejected");
    std::cout<<"Accessibility one-hand overlay tests passed.\n";
}
