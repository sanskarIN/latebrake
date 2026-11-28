#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioScrub.h"
#include <cassert>
#include <cmath>
#include <limits>
#include <random>
using namespace latebrake::studio;
int main() {
    Timeline timeline=fixture::MakeTimeline(240);
    ScrubController controller;
    assert(!controller.Matches(timeline));
    assert(!controller.Seek(timeline,{ScrubMode::Beginning}).accepted);
    assert(controller.Bind(timeline,true));
    assert(controller.Matches(timeline));
    assert(controller.Position().index==0);
    assert(controller.Step(timeline,1).accepted);
    assert(controller.Position().index==1);
    assert(!controller.Step(timeline,-9).accepted);
    assert(controller.Refusals()==1);
    assert(controller.Seek(timeline,{ScrubMode::End}).accepted);
    assert(controller.Position().index==239);
    assert(!controller.Step(timeline,1).accepted);
    assert(controller.Seek(timeline,{ScrubMode::Beginning}).accepted);
    auto midpoint=controller.Seek(timeline,{ScrubMode::Fraction,SnapPolicy::Nearest,0.5});
    assert(midpoint.accepted);
    assert(std::abs(midpoint.position.fraction-0.5)<1e-9);
    assert(midpoint.position.index==119||midpoint.position.index==120);
    assert(!controller.Seek(timeline,{ScrubMode::Fraction,SnapPolicy::Nearest,-1}).accepted);
    assert(!controller.Seek(timeline,{ScrubMode::Fraction,SnapPolicy::Nearest,2}).accepted);
    assert(!controller.Seek(timeline,{ScrubMode::Fraction,SnapPolicy::Nearest,
        std::numeric_limits<double>::quiet_NaN()}).accepted);
    assert(!controller.Seek(timeline,{ScrubMode::Seconds,SnapPolicy::Nearest,
        std::numeric_limits<double>::infinity()}).accepted);
    assert(controller.Seek(timeline,{ScrubMode::Seconds,SnapPolicy::Exact,
        timeline.At(60)->activeSeconds}).accepted);
    assert(controller.Position().index==60);
    assert(!controller.Seek(timeline,{ScrubMode::Seconds,SnapPolicy::Exact,
        timeline.At(60)->activeSeconds+0.014}).accepted);
    assert(controller.Seek(timeline,{ScrubMode::Seconds,SnapPolicy::Forward,
        timeline.At(60)->activeSeconds+0.014}).position.index==61);
    assert(controller.Seek(timeline,{ScrubMode::Seconds,SnapPolicy::Backward,
        timeline.At(60)->activeSeconds+0.014}).position.index==60);
    assert(controller.Seek(timeline,{ScrubMode::SourceFrames,SnapPolicy::Exact,0,101}).accepted);
    assert(controller.Position().sourceFrame==101);
    assert(!controller.Seek(timeline,{ScrubMode::SourceFrames,SnapPolicy::Exact,0,0}).accepted);
    assert(!controller.Seek(timeline,{ScrubMode::SourceFrames,SnapPolicy::Exact,0,300}).accepted);
    assert(controller.Seek(timeline,{ScrubMode::SourceFrames,SnapPolicy::Nearest,0,300}).accepted);
    assert(controller.Position().index==239);
    assert(!controller.Seek(timeline,{ScrubMode::End,SnapPolicy::Nearest,0,0,0,999}).accepted);
    controller.SetEnabled(false);
    assert(!controller.Seek(timeline,{ScrubMode::Beginning}).accepted);
    assert(controller.Position().index==239);
    controller.SetEnabled(true);
    EventJournal events;
    assert(!controller.JumpEvent(timeline,events,0).accepted);
    std::mt19937_64 rng(2109);
    for(int i=0;i<3000;++i) {
        std::size_t index=static_cast<std::size_t>(rng()%240);
        auto request=ScrubRequest{ScrubMode::Samples,SnapPolicy::Exact,0,0,index};
        auto result=controller.Seek(timeline,request);
        assert(result.accepted&&result.position.index==index);
        assert(result.position.sourceFrame==timeline.At(index)->sourceFrame);
        assert(ValidScrubPosition(result.position,timeline));
    }
    Timeline changed=fixture::MakeTimeline(3);
    Frame extra=*changed.Last();extra.sourceFrame++;extra.activeSeconds+=0.05;
    extra.attempt=100; // rejected by timeline, original remains unchanged
    assert(!changed.Record(extra).accepted);
    assert(!controller.Matches(changed));
    controller.Reset();
    assert(!controller.Position().valid);
    assert(controller.Refusals()==0);
    return 0;
}
