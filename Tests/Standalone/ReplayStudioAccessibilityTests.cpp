#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioAccessibility.h"
#include <cassert>
#include <cmath>
#include <limits>
#include <string>
using namespace latebrake::studio;
int main() {
    const UiColor white{1,1,1,1};
    const UiColor black{0,0,0,1};
    assert(std::abs(ContrastRatio(white,black)-21.0)<1e-8);
    assert(ClassifyContrast(21.0)==ContrastLevel::EnhancedTextAcceptable);
    assert(ClassifyContrast(4.5)==ContrastLevel::StandardTextAcceptable);
    assert(ClassifyContrast(2.5)==ContrastLevel::NonTextAcceptable);
    assert(ClassifyContrast(1.0)==ContrastLevel::Insufficient);
    assert(!ValidUiColor({1.1,0,0,1}));
    assert(!ValidUiColor({std::numeric_limits<double>::quiet_NaN(),0,0,1}));
    auto palette=AuditPalette(white,black,white,white);
    assert(palette.valid&&palette.standardTextEligible);
    assert(palette.smallGlyphEligible);
    palette=AuditPalette(black,black,black,black);
    assert(!palette.standardTextEligible&&!palette.smallGlyphEligible);
    assert(!AuditPalette({2,0,0,1},black,white,white).valid);
    auto timeline=fixture::MakeTimeline(10);
    auto spoken=BuildObservationCaption(timeline.Evaluate(0.2),0);
    assert(spoken.valid&&spoken.focus==0);
    assert(spoken.Text().find("Observed car 1")!=std::string::npos);
    assert(spoken.Text().find("No race verdict")!=std::string::npos);
    assert(!spoken.revealsRawActorId&&!spoken.announcesUnverifiedClaim);
    AccessibilityPreferences p;
    p.captionsEnabled=false;
    assert(!BuildObservationCaption(timeline.Evaluate(0.2),0,p).valid);
    assert(!BuildObservationCaption({},0).valid);
    assert(!BuildObservationCaption(timeline.Evaluate(0.2),-1).valid);
    p.captionsEnabled=true;
    p.preferredTextScale=4.0;
    assert(!ValidAccessibilityPreferences(p));
    for(unsigned i=0;i<static_cast<unsigned>(StudioFocusTarget::Count);++i) {
        const auto description=DescribeStudioControl(static_cast<StudioFocusTarget>(i));
        assert(description.valid&&!description.mutatesGameplay);
        assert(description.keyboardOperable&&!description.requiresMouse);
    }
    assert(!DescribeStudioControl(StudioFocusTarget::Count).valid);
    return 0;
}
