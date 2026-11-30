#include "Accessibility/RaceAccessibilitySnapshot.h"
#include "AccessibilityPresentationTestSupport.h"
#include <iostream>

int main()
{
    using namespace latebrake::accessibility;
    using namespace latebrake::accessibility::test;
    auto state=BasicRaceState();
    state.wrongWay=true;
    state.collisionRisk=true;
    state.fuelLow=true;
    state.newRecord=true;
    const auto snapshot=BuildRaceAccessibilitySnapshot(state);
    Require(snapshot.valid && snapshot.count==4,"snapshot items");
    Require(snapshot.items[0].safetyRelevant &&
            snapshot.items[1].safetyRelevant,
            "safety first");
    Require(SnapshotSafetyFirst(snapshot),"ordering invariant");
    state.speedKph=2000.0;
    Require(!BuildRaceAccessibilitySnapshot(state).valid,
            "invalid telemetry rejected");
    std::cout << "Accessibility race snapshot tests passed.\n";
}
