#include "Accessibility/PromptHistory.h"
#include "AccessibilityPresentationTestSupport.h"
#include <iostream>

int main()
{
    using namespace latebrake::accessibility;
    using namespace latebrake::accessibility::test;
    PromptHistory history;
    Require(history.Record({ControlAction::Brake,
        InputDeviceKind::KeyboardMouse,1.0,true,false}),"shown");
    Require(history.Record({ControlAction::Brake,
        InputDeviceKind::KeyboardMouse,2.0,true,true}),"activated");
    auto summary=history.Summarize(ControlAction::Brake);
    Require(summary.valid && summary.shown==2 &&
            summary.activated==1 &&
            summary.activationRate==0.5 &&
            summary.lastShownSeconds==2.0,"summary");
    Require(!history.Record({ControlAction::Brake,
        InputDeviceKind::KeyboardMouse,0.5,true,false}),
        "time regression");
    for(std::size_t i=0;i<PromptHistory::Capacity+10;i++)
        history.Record({ControlAction::Throttle,
            InputDeviceKind::KeyboardMouse,10.0+i,true,false});
    Require(history.Size()==PromptHistory::Capacity,
            "bounded prompt history");
    std::cout<<"Accessibility prompt history tests passed.\n";
}
