#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioInputFocus.h"
#include <cassert>
using namespace latebrake::studio;
int main() {
    auto timeline=fixture::MakeTimeline(70);
    PlaybackController playback;
    assert(playback.Bind(timeline));
    assert(playback.GrantFocus(true));
    StudioFocusController input;
    assert(!input.Active());
    assert(!input.Bind(0,true,true));
    assert(input.Bind(17,true,true));
    StudioInputEvent event;
    event.attempt=17;event.sequence=1;event.wallSeconds=1.0;
    event.localController=true;event.menuVisible=true;
    event.windowFocused=true;event.pressed=true;
    event.key=StudioKey::KeyK;
    auto routed=input.Dispatch(event);
    assert(routed.accepted&&routed.consumed);
    assert(!routed.gameInputModified);
    assert(DispatchStudioPlayback(routed,playback,timeline));
    assert(playback.Read().playing);
    assert(!input.Dispatch(event).accepted);
    event.sequence=2;event.key=StudioKey::Tab;
    routed=input.Dispatch(event);
    assert(routed.accepted);
    assert(routed.target==StudioFocusTarget::PlayPause);
    assert(!DispatchStudioPlayback(routed,playback,timeline));
    event.sequence=3;event.key=StudioKey::ShiftTab;
    assert(input.Dispatch(event).target==StudioFocusTarget::Timeline);
    event.sequence=4;event.key=StudioKey::KeyJ;
    assert(input.Dispatch(event).accepted);
    event.sequence=5;event.key=StudioKey::KeyJ;
    event.repeat=true;
    event.wallSeconds=1.01;
    assert(!input.Dispatch(event).accepted);
    event.wallSeconds=1.15;
    assert(input.Dispatch(event).accepted);
    event.repeat=false;event.sequence=6;event.key=StudioKey::Space;
    event.windowFocused=false;
    assert(!input.Dispatch(event).accepted);
    assert(input.Bind(17,true,false));
    assert(!input.Active());
    assert(input.Bind(17,true,true));
    event.windowFocused=true;
    assert(input.Dispatch(event).accepted);
    event.sequence=7;event.modalOpen=true;
    assert(!input.Dispatch(event).accepted);
    event.modalOpen=false;event.textEditing=true;
    assert(!input.Dispatch(event).accepted);
    event.textEditing=false;event.attempt=18;
    assert(!input.Dispatch(event).accepted);
    assert(input.Bind(18,true,true));
    event.sequence=8;event.key=StudioKey::KeyK;
    assert(input.Dispatch(event).accepted);
    assert(input.Focus()==StudioFocusTarget::Timeline);
    assert(!input.Bind(18,false,true));
    assert(!input.Active());
    for(unsigned i=0;i<static_cast<unsigned>(StudioFocusTarget::Count);++i)
        assert(StudioFocusController::NextTarget(
            StudioFocusController::PreviousTarget(
                static_cast<StudioFocusTarget>(i)))==static_cast<StudioFocusTarget>(i));
    assert(!ToPlaybackAction(StudioCommand::Close).has_value());
    return 0;
}
