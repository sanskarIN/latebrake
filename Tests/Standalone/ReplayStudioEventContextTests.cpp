#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioEventContext.h"
#include <cassert>
#include <cmath>
#include <limits>
using namespace latebrake::studio;
int main() {
    Timeline timeline;
    EventJournal events;
    for(unsigned i=1;i<=120;++i) {
        auto f=fixture::MakeFrame(i,i*0.05);
        for(auto& car:f.cars){
            car.position.x=i*6;
            car.velocity.x=120;
        }
        if(i>=35)f.cars[0].brake=0.7;
        if(i>=70)f.cars[0].throttle=0.7;
        if(i>=90)f.cars[0].steering=0.85;
        assert(timeline.Record(f).accepted);
        assert(events.Observe(f));
    }
    assert(events.Size()>=3);
    auto contexts=CollectEventContexts(timeline,events);
    assert(contexts.valid);
    assert(contexts.sourceEvents==events.Size());
    assert(contexts.inspected==events.Size());
    assert(contexts.retained>=3);
    assert(contexts.lackingCoverage==0);
    assert(!contexts.At(contexts.retained));
    bool foundBrake=false,foundThrottle=false,foundSteering=false;
    for(std::size_t i=0;i<contexts.retained;++i) {
        const auto& ctx=*contexts.At(i);
        assert(ctx.valid);
        assert(ctx.attempt==17);
        assert(ctx.coverageSufficient);
        assert(ctx.before.samples>=2&&ctx.after.samples>=2);
        assert(ctx.before.lastSeconds<ctx.eventSeconds);
        assert(ctx.after.firstSeconds==ctx.eventSeconds);
        assert(ctx.evidenceSecondsBefore>0);
        assert(ctx.evidenceSecondsAfter>0);
        assert(!ctx.officialIncident);
        assert(!ctx.sourceAuthenticated);
        if(ctx.primary==0&&ctx.type==EventType::BrakingOnset) {
            foundBrake=true;
            assert(ctx.brakeInputChange>0.0);
        }
        if(ctx.primary==0&&ctx.type==EventType::AccelerationOnset) {
            foundThrottle=true;
            assert(ctx.throttleInputChange>0.0);
        }
        if(ctx.primary==0&&ctx.type==EventType::HeavySteering) {
            foundSteering=true;
        }
    }
    assert(foundBrake&&foundThrottle&&foundSteering);
    auto slot=CollectEventContexts(timeline,events,{},0);
    assert(slot.valid);
    assert(slot.retained>=3);
    assert(slot.retained<=contexts.retained);
    assert(!CollectEventContexts(timeline,events,{},6).valid);
    assert(!CollectEventContexts(Timeline{},events).valid);
    auto settings=EventContextSettings{};
    settings.beforeSeconds=std::numeric_limits<double>::quiet_NaN();
    assert(!CollectEventContexts(timeline,events,settings).valid);
    settings={};settings.minimumFramesEachSide=30;
    const auto strict=CollectEventContexts(timeline,events,settings);
    assert(strict.valid);
    assert(strict.retained==0);
    assert(strict.lackingCoverage>0);
    for(std::size_t i=0;i<events.Size();++i) {
        const Event* e=events.At(i);
        assert(e);
        auto ctx=InspectEventContext(timeline,*e);
        assert(ctx.valid);
        auto comparison=CompareContext(ctx,ctx);
        assert(comparison.valid);
        assert(std::abs(comparison.speedDeltaKmh)<1e-8);
        assert(!comparison.officialComparison);
        Event foreign=*e;
        foreign.attempt=9999;
        assert(!InspectEventContext(timeline,foreign).valid);
        foreign=*e;
        foreign.seconds+=0.5;
        assert(!InspectEventContext(timeline,foreign).valid);
        foreign=*e;
        foreign.sourceFrame=999;
        assert(!InspectEventContext(timeline,foreign).valid);
        assert(!CompareContext({},ctx).valid);
    }
    Event arbitrary{};
    assert(!InspectEventContext(timeline,arbitrary).valid);
}
