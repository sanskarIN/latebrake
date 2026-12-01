#include "Accessibility/FlashSafetyLimiter.h"
#include "AccessibilityPresentationTestSupport.h"
#include <iostream>

int main()
{
    using namespace latebrake::accessibility;
    using namespace latebrake::accessibility::test;
    FlashSafetyLimiter limiter;
    FlashPreferences prefs;
    prefs.reducedFlash=true;
    auto first=limiter.Apply(prefs,{0.0,0.2});
    Require(first.valid && first.changed,"initial flash sample");
    auto quick=limiter.Apply(prefs,{0.05,1.0});
    Require(quick.valid && quick.limitedByFrequency &&
            quick.luminance==first.luminance,
            "rapid transition held");
    auto later=limiter.Apply(prefs,{0.4,1.0});
    Require(later.valid && later.changed && later.limitedByMagnitude,
            "later magnitude limited");
    Require(limiter.RecentTransitions(0.5,1.0)>=1,
            "transition history");
    Require(!limiter.Apply(prefs,{-1.0,0.5}).valid,
            "negative time rejected");
    std::cout << "Accessibility flash safety tests passed.\n";
}
