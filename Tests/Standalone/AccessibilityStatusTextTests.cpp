#include "Accessibility/StatusTextFormatter.h"
#include "AccessibilityPresentationTestSupport.h"
#include <iostream>

int main()
{
    using namespace latebrake::accessibility;
    using namespace latebrake::accessibility::test;
    const auto lap=FormatLapStatus(2,3);
    Require(lap.valid && lap.primary=="Lap 2 of 3","lap text");
    Require(!FormatLapStatus(4,3).valid,"invalid lap");
    const auto gate=FormatGateStatus(1,4);
    Require(gate.valid && gate.primary=="Gate 1 of 4","gate text");
    auto state=BasicRaceState();
    state.wrongWay=true;
    state.fuelLow=true;
    auto snapshot=BuildRaceAccessibilitySnapshot(state);
    const auto best=HighestPriorityStatusText(snapshot);
    Require(best.valid && best.primary=="Wrong way",
            "highest severity text");
    std::cout<<"Accessibility status text tests passed.\n";
}
