#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioSafetyMargins.h"
#include <cassert>
#include <cmath>
#include <limits>
using namespace latebrake::studio;

static Timeline Pairs(bool converge=false,int count=100) {
    Timeline timeline;
    for(int i=1;i<=count;++i) {
        auto frame=fixture::MakeFrame(i,i*0.05);
        for(std::size_t s=0;s<CarCount;++s) {
            auto& car=frame.cars[s];
            car.position={100+static_cast<double>(i)*2,
                static_cast<double>(s)*700.0,0};
            car.velocity={40,0,0};
        }
        if(converge) {
            auto& b=frame.cars[1];
            b.position.y=700.0-static_cast<double>(i)*15.0;
            b.velocity.y=-300;
        }
        assert(timeline.Record(frame).accepted);
    }
    return timeline;
}
int main() {
    const auto base=Pairs();
    const auto approach=Pairs(true);
    assert(!ReviewSafetyMargins(Timeline{}).valid);
    auto margins=ReviewSafetyMargins(base);
    assert(margins.valid);
    assert(margins.frames==100);
    assert(margins.observedSeconds>4.9);
    assert(margins.attempt==17);
    assert(!margins.officialIncidentDecision);
    assert(!margins.Pair(0,0));
    assert(!margins.Pair(-1,1));
    assert(!margins.Pair(0,6));
    assert(margins.Pair(0,1)==margins.Pair(1,0));
    for(int i=0;i<6;++i)for(int j=i+1;j<6;++j) {
        const auto* p=margins.Pair(i,j);
        assert(p);
        assert(p->valid);
        assert(p->firstSlot==i&&p->secondSlot==j);
        assert(p->observations==100);
        assert(!p->collisionDetermined);
        assert(p->minimumObservedCm>=0);
    }
    assert(std::abs(margins.Pair(0,1)->minimumObservedCm-700.0)<0.01);
    auto m2=ReviewSafetyMargins(approach);
    assert(m2.valid);
    assert(m2.Pair(0,1)->minimumObservedCm<margins.Pair(0,1)->minimumObservedCm);
    assert(m2.Pair(0,1)->maximumMeasuredClosingCmps>0.0);
    assert(m2.Pair(0,1)->potentialApproachSeconds>0.0);
    auto diff=CompareSafetyMargins(margins,m2);
    assert(diff.valid);
    assert(diff.comparablePairs==15);
    assert(diff.meanClosestObservedDeltaCm<0.0);
    assert(!diff.officialSafetyRating);
    assert(!CompareSafetyMargins({},margins).valid);
    assert(!CompareSafetyMargins(margins,{}).valid);
    const auto frame=*approach.At(8);
    auto p=ProjectPairMargin(frame,0,1);
    assert(p.valid);
    assert(p.observedSeparationCm>p.projectedNearestSeparationCm);
    assert(p.timeToNearestSeconds>0.0);
    assert(p.withinLookahead);
    assert(!p.couldEstablishCollision);
    assert(!p.authoritativeCarOrder);
    assert(!ProjectPairMargin(frame,0,0).valid);
    assert(!ProjectPairMargin(frame,0,9).valid);
    auto bad=MarginSettings{};bad.nearDistanceCm=std::numeric_limits<double>::infinity();
    assert(!bad.Valid());
    assert(!ReviewSafetyMargins(base,bad).valid);
    assert(!ProjectPairMargin(frame,0,1,bad).valid);
    auto shortWindow=ReviewSafetyMargins(base,{},TimeRange{1.0,2.0},true);
    assert(shortWindow.valid);
    assert(shortWindow.frames>=20);
    assert(shortWindow.observedSeconds<margins.observedSeconds);
    auto lowConfidence=Pairs();
    // Replay timeline is immutable to readers; create a separately recorded
    // low-confidence sequence and refuse to infer proximity from it.
    Timeline weak;
    for(int i=1;i<=50;++i) {
        auto f=fixture::MakeFrame(i,i*0.05);
        for(auto& c:f.cars)c.roadConfidence=0.80;
        assert(weak.Record(f).accepted);
    }
    auto filtered=ReviewSafetyMargins(weak,MarginSettings{1200,550,75,3,0.90});
    assert(filtered.valid);
    for(const auto& p2:filtered.pairs) {
        assert(!p2.valid);
        assert(p2.lowConfidenceSamples==50);
        assert(p2.minimumObservedCm==0);
    }
}
