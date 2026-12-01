#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioShotScheduler.h"
#include <cassert>
using namespace latebrake::studio;
int main() {
    const auto timeline=fixture::MakeTimeline(100);
    EventJournal journal;
    for(std::size_t i=0;i<timeline.Size();++i) {
        auto frame=*timeline.At(i);
        frame.cars[0].brake=i>=20&&i<=22?0.8:0.0;
        assert(journal.Observe(frame));
    }
    auto highlights=SuggestHighlights(timeline,journal);
    assert(highlights.valid);
    auto schedule=ProposeShotSchedule(timeline,highlights);
    assert(schedule.valid);
    assert(schedule.count>=1);
    assert(ValidShotSchedule(schedule,timeline));
    assert(!schedule.automaticallyApplied);
    assert(!schedule.shots[0].nativeCameraInstalled);
    assert(!schedule.shots[0].collisionClearanceKnown);
    assert(ShotAt(schedule,schedule.shots[0].range.start));
    assert(!ShotAt(schedule,900.0));
    assert(ShotForEvent(EventType::BrakingOnset)==CameraShot::Bonnet);
    assert(ShotForEvent(EventType::SideBySide)==CameraShot::LeftSide);
    assert(!ValidShotScheduleSettings({.autoInstallNativeCameras=true}));
    assert(!ProposeShotSchedule(timeline,highlights,
        {.allowOcclusionAssumptions=true}).valid);
}
