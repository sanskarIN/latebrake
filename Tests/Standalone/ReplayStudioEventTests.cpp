#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioEvents.h"
#include <cassert>
using namespace latebrake::studio;
int main() {
    EventJournal journal;
    auto f=fixture::MakeFrame(1,0.05);
    assert(journal.Observe(f));
    f=fixture::MakeFrame(2,0.10);
    f.cars[0].brake=0.6;
    f.cars[1].throttle=0.8;
    f.cars[2].steering=0.9;
    f.cars[3].roadConfidence=0.82;
    assert(journal.Observe(f));
    assert(journal.Size()>=4);
    assert(journal.CountType(EventType::BrakingOnset)==1);
    assert(journal.CountType(EventType::AccelerationOnset)==1);
    assert(journal.CountType(EventType::HeavySteering)==1);
    assert(journal.CountType(EventType::LowRoadConfidence)==1);
    assert(!journal.NextEvent(9999.0));
    assert(journal.NextEvent(0.05));
    assert(journal.NextEvent(0.05,0));
    for(std::size_t i=0;i<journal.Size();++i) {
        assert(ValidEvent(*journal.At(i)));
        assert(!journal.At(i)->officialTimingVerdict);
        assert(!journal.At(i)->collisionVerdict);
    }
    assert(!journal.Observe(f));
    assert(journal.Rejected()==1);
    f=fixture::MakeFrame(3,0.15);
    assert(journal.Observe(f));
    assert(journal.Size()>=4);
    assert(!ValidEventThresholds({0.0,0.9,0.7,0.85,1000,700,150,250,0.1}));
    journal.Reset();
    assert(journal.Size()==0);
    assert(journal.Rejected()==0);
}
