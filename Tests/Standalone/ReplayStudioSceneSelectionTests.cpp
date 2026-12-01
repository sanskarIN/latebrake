#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioSceneSelection.h"
#include <cassert>
#include <cmath>
#include <limits>
#include <random>
using namespace latebrake::studio;
int main(){
    Timeline timeline=fixture::MakeTimeline(120);
    SchematicRect map{20,30,800,550};
    const auto* latest=timeline.Last();
    const auto xy=ProjectSchematic(latest->cars[2].position,map);
    SceneSelectionPolicy policy;
    policy.hitRadiusPx=5.0;
    TimeRange recent{latest->activeSeconds-0.1,latest->activeSeconds};
    auto hit=PickReplaySceneSource(timeline,map,xy.x,xy.y,policy,2,recent);
    assert(ValidSceneSourceHit(hit));
    assert(hit.focus==2);
    assert(hit.actor==102);
    assert(hit.attempt==17);
    assert(hit.revision==3);
    assert(hit.sourceFrame>0);
    assert(hit.sourceSeconds<=latest->activeSeconds);
    assert(hit.screenDistancePx<=policy.hitRadiusPx);
    assert(hit.exactSourceSample);
    assert(!hit.movesPhysicalActor&&!hit.changesRaceOrder);
    ReplaySceneSelectionController controller;
    assert(controller.Select(hit,1,true,true,true));
    assert(controller.IsBound(timeline));
    assert(!controller.Select(hit,1,true,true,true));
    assert(controller.Select(hit,2,true,true,true));
    assert(controller.State().selectedSlot==2);
    assert(controller.State().sourceFrame==hit.sourceFrame);
    controller.CloseResults();
    assert(!controller.State().valid);
    assert(controller.Select(hit,3,true,true,true));
    controller.LoseFocus();
    assert(!controller.IsBound(timeline));
    assert(!controller.Select(hit,4,false,true,true));
    assert(!controller.Select(hit,5,true,true,false));
    assert(!controller.Select(hit,5,true,false,true));
    assert(!PickReplaySceneSource(timeline,map,-200,-200,policy).valid);
    assert(!PickReplaySceneSource(timeline,map,xy.x,xy.y,policy,9).valid);
    assert(!PickReplaySceneSource(timeline,map,xy.x,xy.y,policy,-2).valid);
    SceneSelectionPolicy invalid;invalid.maximumCandidateFrames=MaximumSamples+1;
    assert(!PickReplaySceneSource(timeline,map,xy.x,xy.y,invalid).valid);
    assert(!PickReplaySceneSource(timeline,map,xy.x,xy.y,policy,2,
        {latest->activeSeconds+1.0,latest->activeSeconds+2.0}).valid);
    auto forged=hit;
    forged.movesPhysicalActor=true;
    assert(!ValidSceneSourceHit(forged));
    forged=hit;forged.exactSourceSample=false;
    assert(!ValidSceneSourceHit(forged));
    forged=hit;forged.sourceSeconds=std::numeric_limits<double>::quiet_NaN();
    assert(!ValidSceneSourceHit(forged));
    std::mt19937 random(4882);
    for(int i=0;i<200;++i) {
        const auto index=static_cast<std::size_t>(random()%120);
        const auto slot=static_cast<std::size_t>(random()%6);
        const Frame* frame=timeline.At(index);
        auto projected=ProjectSchematic(frame->cars[slot].position,map);
        const auto selected=PickReplaySceneSource(timeline,map,
            projected.x,projected.y,{},static_cast<int>(slot),
            {frame->activeSeconds,frame->activeSeconds+0.05});
        assert(selected.valid);
        assert(ValidSceneSourceHit(selected));
        assert(selected.focus==static_cast<int>(slot));
    }
}
