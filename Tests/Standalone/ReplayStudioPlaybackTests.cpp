#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioPlayback.h"
#include <cassert>
using namespace latebrake::studio;
int main() {
    PlaybackController controller;
    Timeline empty;
    assert(!controller.Bind(empty));
    auto t=fixture::MakeTimeline();
    assert(controller.Bind(t));
    assert(controller.Read().valid);
    assert(!controller.Read().playing);
    assert(!controller.Read().mutatesGame);
    assert(!controller.Read().sceneCameraInstalled);
    assert(controller.Read().focusActor==100);
    assert(!controller.Seek(1.0));
    assert(controller.GrantFocus(true));
    assert(controller.Seek(1.0));
    assert(std::abs(controller.Fraction()-(1.0-0.05)/(5.0-0.05))<1e-7);
    assert(controller.Evaluate(t).valid);
    PlaybackCommand play{PlaybackAction::Play,1,17,0,true};
    assert(controller.Command(play,t));
    assert(controller.Read().playing);
    assert(controller.Tick(100.0,t));
    assert(controller.Tick(100.05,t));
    assert(std::abs(controller.Read().cursorSeconds-1.05)<1e-8);
    assert(!controller.Command(play,t));
    assert(controller.Read().rejectedCommands>=2);
    assert(controller.Command({PlaybackAction::SpeedFaster,2,17,0,true},t));
    assert(controller.Rate()==1.5);
    assert(controller.Command({PlaybackAction::FocusNext,3,17,0,true},t));
    assert(controller.Read().focusSlot==1);
    assert(controller.Read().focusActor==101);
    assert(controller.Command({PlaybackAction::FocusPrevious,4,17,0,true},t));
    assert(controller.Read().focusSlot==0);
    assert(controller.Command({PlaybackAction::SeekEnd,5,17,0,true},t));
    assert(controller.Read().cursorSeconds==5.0);
    assert(!controller.Read().playing);
    assert(controller.Command({PlaybackAction::SeekStart,6,17,0,true},t));
    assert(controller.Read().cursorSeconds==0.05);
    assert(controller.Command({PlaybackAction::Play,7,17,0,true},t));
    assert(controller.Tick(200.0,t));
    assert(!controller.Tick(220.0,t));
    assert(!controller.Read().playing);
    assert(controller.GrantFocus(false));
    assert(!controller.Command({PlaybackAction::Play,8,17,0,true},t));
    assert(controller.Read().cursorSeconds==0.05);
}
