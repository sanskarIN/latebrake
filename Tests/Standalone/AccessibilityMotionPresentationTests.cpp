#include "Accessibility/MotionPresentationPolicy.h"
#include "AccessibilityPresentationTestSupport.h"
#include <iostream>

int main()
{
    using namespace latebrake::accessibility;
    using namespace latebrake::accessibility::test;
    CameraPresentationDemand demand;
    demand.requestedShake=1.0;
    demand.requestedFovDeltaDegrees=10.0;
    demand.requestedLookAheadDegrees=20.0;
    demand.requestedRollDegrees=8.0;
    demand.abruptCutRequested=true;
    auto minimal=PresetMotionComfort(MotionComfortPreset::Minimal);
    const auto out=ApplyMotionComfort(minimal,demand);
    Require(out.valid && out.shake==0.0 &&
            out.fovDeltaDegrees==0.0 &&
            out.rollDegrees==0.0 &&
            out.horizonLocked && !out.abruptCutAllowed,
            "minimal motion presentation");
    auto full=PresetMotionComfort(MotionComfortPreset::Full);
    Require(ApplyMotionComfort(full,demand).abruptCutAllowed,
            "full motion permits requested cut");
    Require(LimitCameraTransitionRate(0.0,10.0,0.1,20.0)==2.0,
            "transition slew");
    std::cout<<"Accessibility motion presentation tests passed.\n";
}
