#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioPlaybackQueue.h"
#include <cassert>
#include <cmath>
using namespace latebrake::studio;
static Timeline Build(EventJournal& events) {
    Timeline t;
    for(unsigned i=1;i<=140;++i) {
        auto f=fixture::MakeFrame(i,i*0.05);
        if(i>=30&&i<50)f.cars[0].brake=0.7;
        if(i>=70&&i<90)f.cars[1].throttle=0.85;
        if(i>=105)f.cars[2].steering=0.9;
        assert(t.Record(f).accepted);
        assert(events.Observe(f));
    }
    return t;
}
int main() {
    EventJournal events;
    auto frames=Build(events);
    auto suggestions=SuggestHighlights(frames,events);
    assert(suggestions.valid);
    assert(suggestions.count>=2);
    PlaybackQueue queue;
    assert(!PlaybackQueueConsistent(queue));
    assert(!queue.Bind({},frames));
    assert(queue.Bind(suggestions,frames));
    assert(PlaybackQueueConsistent(queue));
    assert(queue.State().attempt==17);
    assert(queue.State().items>0);
    assert(queue.Selected());
    auto first=queue.Selected()->sourceRange;
    assert(queue.State().sourceCursorSeconds==first.start);
    assert(!queue.State().playing);
    assert(!queue.Accept({QueueControl::Play,1,17,10.0,0,-1,false,true}));
    assert(!queue.Accept({QueueControl::Play,1,18,10.0,0,-1,true,true}));
    assert(queue.Accept({QueueControl::Play,1,17,10.0,0,-1,true,true}));
    assert(queue.State().playing);
    assert(!queue.Accept({QueueControl::Play,1,17,10.0,0,-1,true,true}));
    assert(queue.Tick(10.0,true,true));
    assert(queue.Tick(10.1,true,true));
    assert(queue.State().sourceCursorSeconds>first.start);
    assert(queue.Evaluate(frames).valid);
    assert(!queue.Tick(40.0,true,true));
    assert(!queue.State().playing);
    assert(queue.Accept({QueueControl::SeekWithinClip,2,17,40,0.5,-1,true,true}));
    assert(std::abs(queue.State().sourceCursorSeconds-
        (first.start+first.end)/2)<1e-7);
    assert(!queue.Accept({QueueControl::SeekWithinClip,3,17,40,1.5,-1,true,true}));
    assert(!queue.Accept({QueueControl::ChangeFocus,3,17,40,0,6,true,true}));
    assert(queue.Accept({QueueControl::ChangeFocus,3,17,40,0,4,true,true}));
    assert(queue.State().focusSlot==4);
    assert(queue.Accept({QueueControl::SetRate,4,17,40,1.75,-1,true,true}));
    assert(queue.State().rate==1.75);
    assert(!queue.Accept({QueueControl::SetRate,5,17,40,99,-1,true,true}));
    assert(queue.Accept({QueueControl::Restart,5,17,40,0,-1,true,true}));
    assert(queue.State().sourceCursorSeconds==first.start);
    if(queue.State().items>1) {
        assert(queue.Accept({QueueControl::Next,6,17,40,0,-1,true,true}));
        assert(queue.State().selected==1);
        assert(queue.State().focusSlot==queue.Selected()->focusSlot);
        assert(queue.Accept({QueueControl::Previous,7,17,40,0,-1,true,true}));
        assert(queue.State().selected==0);
    }
    assert(PlaybackQueueConsistent(queue));
    assert(queue.Accept({QueueControl::Toggle,8,17,40,0,-1,true,true}));
    assert(queue.State().playing);
    queue.OnFocusLost();
    assert(!queue.State().playing);
    assert(queue.Accept({QueueControl::Play,9,17,40,0,-1,true,true}));
    queue.OnMenuClosed();
    assert(!queue.State().playing);
    assert(queue.Accept({QueueControl::Stop,10,17,40,0,-1,true,true}));
    assert(!queue.State().playing);
    assert(queue.State().sourceCursorSeconds==first.start);
    Timeline different;
    for(unsigned i=1;i<=50;++i) {
        auto f=fixture::MakeFrame(i,i*0.05);f.attempt=999;
        assert(different.Record(f).accepted);
    }
    assert(!queue.Evaluate(different).valid);
    queue.OnRestart();
    assert(!queue.State().valid);
    assert(!queue.Evaluate(frames).valid);
}
