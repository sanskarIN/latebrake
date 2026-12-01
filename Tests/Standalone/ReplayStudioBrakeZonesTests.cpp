#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioBrakeZones.h"
#include <cassert>
#include <cmath>
#include <limits>
using namespace latebrake::studio;

static Timeline BuildEpisodes(bool duplicate=false) {
    Timeline t;
    for(unsigned i=1;i<=160;++i) {
        auto f=fixture::MakeFrame(i,static_cast<double>(i)*0.05);
        for(auto& c:f.cars) {
            c.velocity={500.0,0.0,0.0};
            c.position.x=static_cast<double>(i)*25.0;
        }
        if((i>=20&&i<=34)||(i>=65&&i<=90)||(duplicate&&i>=130&&i<=150))
            f.cars[0].brake=0.65;
        assert(t.Record(f).accepted);
    }
    return t;
}
int main() {
    const auto t=BuildEpisodes();
    assert(!AnalyzeBrakeZones(t,-1).valid);
    assert(!AnalyzeBrakeZones(t,6).valid);
    assert(!AnalyzeBrakeZones(Timeline{},0).valid);
    auto review=AnalyzeBrakeZones(t,0);
    assert(review.valid);
    assert(review.attempt==17);
    assert(review.accepted==2);
    assert(review.brakingSeconds>1.5);
    assert(review.brakingDistanceMeters>0);
    assert(review.highestDecelerationMps2==0);
    assert(review.At(2)==nullptr);
    for(std::size_t i=0;i<review.accepted;++i) {
        const auto& z=*review.At(i);
        assert(ValidBrakeZone(z));
        assert(z.firstSourceFrame>0);
        assert(z.endSeconds>z.startSeconds);
        assert(z.averageInput<=z.peakInput);
        assert(!z.changedRaceOutcome);
    }
    assert(review.zones[0].endSeconds<review.zones[1].startSeconds);
    auto compare=CompareBrakeZoneReviews(review,AnalyzeBrakeZones(BuildEpisodes(true),0));
    assert(compare.valid);
    assert(compare.episodeCountDelta==1);
    assert(!compare.officialPaceDifference);
    assert(!CompareBrakeZoneReviews({},review).valid);
    auto bad=BrakeZoneSettings{};
    bad.entry=std::numeric_limits<double>::quiet_NaN();
    assert(!AnalyzeBrakeZones(t,0,bad).valid);
    bad={};bad.release=0.34;
    assert(!bad.Valid());
    auto shortRange=AnalyzeBrakeZones(t,0,{},TimeRange{1.0,1.15},true);
    assert(shortRange.valid);
    assert(shortRange.accepted==1);
    auto emptyRange=AnalyzeBrakeZones(t,0,{},TimeRange{6.0,6.2},true);
    assert(emptyRange.valid);
    assert(emptyRange.accepted==0);
    auto longSettings=BrakeZoneSettings{};
    longSettings.minimumDuration=1.5;
    const auto demanding=AnalyzeBrakeZones(t,0,longSettings);
    assert(demanding.valid);
    assert(demanding.accepted==0);
    assert(demanding.skippedTooShort==2);
    Timeline confidence;
    for(unsigned i=1;i<=50;++i) {
        auto f=fixture::MakeFrame(i,i*0.05);
        for(auto& c:f.cars) {
            c.velocity={400.0,0.0,0.0};
            c.position.x=i*20.0;
        }
        f.cars[0].brake=0.5;
        if(i>=25&&i<=27)f.cars[0].roadConfidence=0.80;
        assert(confidence.Record(f).accepted);
    }
    auto interrupted=AnalyzeBrakeZones(confidence,0);
    assert(interrupted.valid);
    assert(interrupted.rejectedConfidence>=3);
    assert(interrupted.accepted==2);
    Timeline many;
    for(unsigned i=1;i<=480;++i) {
        auto f=fixture::MakeFrame(i,0.05*i);
        for(auto& c:f.cars){c.velocity={500,0,0};c.position.x=25.0*i;}
        f.cars[0].brake=(i/4)%2?0.6:0.0;
        assert(many.Record(f).accepted);
    }
    auto bounded=AnalyzeBrakeZones(many,0,{0.35,0.16,12,0.05,0.05,0.81});
    assert(bounded.valid);
    assert(bounded.accepted<=BrakeZoneCapacity);
    for(std::size_t i=0;i<bounded.accepted;++i)
        assert(ValidBrakeZone(*bounded.At(i)));
}
