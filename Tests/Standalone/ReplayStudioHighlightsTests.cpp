#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioHighlights.h"
#include <cassert>
using namespace latebrake::studio;
int main() {
    const auto timeline=fixture::MakeTimeline(50);
    EventJournal journal;
    for(std::size_t i=0;i<timeline.Size();++i) {
        Frame f=*timeline.At(i);
        f.cars[0].brake=i>=12&&i<=16?0.6:0.0;
        f.cars[1].throttle=i>=26&&i<=29?0.8:0.0;
        assert(journal.Observe(f));
    }
    assert(journal.Size()>=2);
    auto suggestions=SuggestHighlights(timeline,journal);
    assert(suggestions.valid);
    assert(suggestions.count>=1);
    assert(!suggestions.officiallyRanked);
    ClipEditor editor;
    assert(editor.Bind(timeline));
    for(std::size_t i=0;i<suggestions.count;++i) {
        const auto& h=suggestions.items[i];
        assert(ValidHighlight(h,timeline));
        assert(!h.officialPositionChange);
        assert(!h.officialCollisionEvidence);
        assert(!AddSuggestedClip(editor,h,timeline,false));
        assert(AddSuggestedClip(editor,h,timeline,true));
    }
    assert(editor.Read().count==suggestions.count);
    assert(!ValidHighlightPolicy({.allowOfficialPassClaims=true}));
    assert(!SuggestHighlights({},journal).valid);
    assert(HighlightOverlapFraction({1,2},{5,6})==0.0);
    assert(HighlightOverlapFraction({1,3},{2,4})>0.0);
}
