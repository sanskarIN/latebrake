#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioMontage.h"
#include <cassert>
using namespace latebrake::studio;
int main() {
    const auto timeline=fixture::MakeTimeline(100);
    ClipEditor editor;
    assert(editor.Bind(timeline));
    assert(!AssembleMontage(editor.Read(),timeline).valid);
    assert(editor.Insert(timeline,0,1,20,0,"Opening").accepted);
    assert(editor.Insert(timeline,1,40,60,2,"Traffic").accepted);
    assert(editor.SetRate(timeline,1,2.0).accepted);
    auto montage=AssembleMontage(editor.Read(),timeline);
    assert(montage.valid);
    assert(montage.count==2);
    assert(!montage.changesRaceTiming);
    assert(!montage.changesRaceProgress);
    assert(std::abs(montage.durationSeconds-1.45)<1e-8);
    auto first=EvaluateMontage(montage,timeline,0.1);
    assert(first.valid&&first.clipId==editor.Read().At(0)->id);
    assert(first.focusSlot==0);
    auto second=EvaluateMontage(montage,timeline,1.0);
    assert(second.valid&&second.segmentIndex==1);
    assert(second.focusSlot==2);
    assert(!second.simulatesCollision);
    assert(!second.changesOfficialClock);
    assert(!EvaluateMontage(montage,timeline,-1.0).valid);
    assert(!EvaluateMontage(montage,timeline,3.0).valid);
    MontagePlayer player;
    assert(player.Bind(montage));
    assert(player.Seek(0.1,montage,true));
    assert(player.Play(montage,true));
    assert(player.Tick(10.0,montage,true));
    assert(player.Tick(10.1,montage,true));
    assert(std::abs(player.Position()-0.2)<1e-7);
    assert(player.ReadFrame(montage,timeline).valid);
    assert(!player.Tick(11.0,montage,false));
    assert(!player.Play(montage,false));
    assert(editor.Insert(timeline,2,62,80,0,"Ending").accepted);
    auto changed=AssembleMontage(editor.Read(),timeline);
    assert(changed.valid);
    assert(!player.Compatible(changed));
    assert(!player.ReadFrame(changed,timeline).valid);
}
