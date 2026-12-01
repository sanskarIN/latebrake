#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioTraffic.h"
#include <cassert>
#include <limits>
using namespace latebrake::studio;
int main() {
    assert(PairIndex(0,1)==0);
    assert(PairIndex(0,5)==4);
    assert(PairIndex(1,2)==5);
    assert(PairIndex(4,5)==14);
    assert(PairIndex(5,0)==PairCount);
    auto timeline=fixture::MakeTimeline();
    auto stats=AnalyzeTraffic(timeline);
    assert(stats.valid);
    assert(stats.pairs.size()==15);
    for(const auto& pair:stats.pairs) {
        assert(pair.valid);
        assert(pair.observations==100);
        assert(!pair.hasOfficialPassVerdict);
        assert(pair.gapsCm.mean>=400.0);
        assert(pair.closestCm>=400.0);
    }
    const auto focus=FocusTraffic(stats,0);
    assert(focus.valid);
    assert(focus.nearestOpponent==1);
    assert(std::abs(focus.nearestGapCm-400.0)<1e-5);
    assert(focus.comparedOpponents==5);
    assert(!focus.officialRankingKnown);
    auto view=timeline.Evaluate(1.0);
    assert(ValidObservation(view));
    auto pair=ObservePair(view,0,1);
    assert(pair.valid&&pair.close&&pair.sideBySide);
    assert(!pair.officialPass&&!pair.collisionConfirmed);
    assert(!ObservePair(view,0,0).valid);
    assert(!ObservePair(view,-1,3).valid);
    view.seconds=std::numeric_limits<double>::infinity();
    assert(!ObservePair(view,1,2).valid);
    assert(AnalyzeTraffic(timeline,{0.25,0.5},true).valid);
    assert(!AnalyzeTraffic(timeline,{1.0,1.0},true).valid);
    Timeline empty;
    assert(!AnalyzeTraffic(empty).valid);
}
