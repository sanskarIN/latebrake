#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioRivalDebrief.h"
#include <cassert>
#include <cmath>
#include <limits>
using namespace latebrake::studio;
int main() {
    auto timeline=fixture::MakeTimeline(100);
    auto review=SummarizeRival(timeline,0,1);
    assert(review.valid&&review.samples==100);
    assert(review.nearestMeters>3.99&&review.nearestMeters<4.01);
    assert(review.meanGapMeters>3.99&&review.meanGapMeters<4.01);
    assert(review.timeNearby>4.0&&review.timeSideBySide>4.0);
    assert(review.windowsUsed==DebriefWindows);
    assert(!review.grantsCredit&&!review.decidesOvertake);
    for(auto& w:review.windows)
        if(w.valid)assert(w.meanMeters>=w.minimumMeters);
    auto all=DebriefFleet(timeline,0);
    assert(all.valid&&all.nearestRival==1);
    assert(all.observations==500);
    assert(!all.officialFinishPositionAvailable);
    assert(!SummarizeRival(timeline,-1,1).valid);
    assert(!SummarizeRival(timeline,1,1).valid);
    assert(!SummarizeRival(timeline,0,6).valid);
    assert(!SummarizeRival({},0,1).valid);
    assert(!DebriefFleet(timeline,10).valid);
    TimeRange t{1.0,2.0};
    review=SummarizeRival(timeline,0,1,t,true);
    assert(review.valid&&review.samples==21);
    assert(review.firstSeconds>=1.0&&review.lastSeconds<=2.0);
    assert(!SummarizeRival(timeline,0,1,{6.0,7.0},true).valid);
    assert(!SummarizeRival(timeline,0,1,{2.0,1.0},true).valid);
    Frame discontinuous=fixture::MakeFrame(101,5.05);
    discontinuous.cars[0].position.y+=1400;
    assert(!timeline.Record(discontinuous).accepted);
    auto again=SummarizeRival(timeline,0,1);
    assert(again.valid&&again.samples==100);
    auto instant=ObserveRival(timeline.Evaluate(0.5),0,1);
    assert(instant.valid&&instant.kind==RivalObservationKind::ObservedParallel);
    assert(!instant.hasOfficialPass&&!instant.causedCollision);
    assert(!ObserveRival({},0,1).valid);
    return 0;
}
