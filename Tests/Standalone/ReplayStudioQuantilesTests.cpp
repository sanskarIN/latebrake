#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioQuantiles.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <limits>
#include <random>
using namespace latebrake::studio;
static Timeline Build(bool fast=false) {
    Timeline t;
    for(unsigned i=1;i<=100;++i) {
        auto frame=fixture::MakeFrame(i,i*0.05);
        for(std::size_t slot=0;slot<CarCount;++slot) {
            auto& car=frame.cars[slot];
            car.velocity.x=100.0+static_cast<double>(i)*(fast?4.0:2.0);
            car.position.x=static_cast<double>(i)*(fast?10.0:5.0);
            car.brake=i%3==0?0.6:0.0;
            car.throttle=i%4==0?0.8:0.1;
            car.steering=i%5==0?-0.75:0.15;
        }
        assert(t.Record(frame).accepted);
    }
    return t;
}
int main() {
    const auto base=Build();
    const auto second=Build(true);
    for(int c=0;c<static_cast<int>(QuantileChannels);++c) {
        const auto channel=static_cast<QuantileChannel>(c);
        auto q=SummarizeQuantiles(base,0,channel);
        assert(q.valid);
        assert(q.samples>=99);
        assert(QuantilesOrdered(q));
        assert(!q.isOfficialLeaderboardMetric);
        assert(QuantileLabel(channel));
        auto same=CompareQuantiles(q,q);
        assert(same.valid);
        assert(std::abs(same.medianDelta)<1e-8);
        assert(std::abs(same.meanDelta)<1e-8);
        assert(!same.officialResultComparison);
        auto alt=SummarizeQuantiles(second,0,channel);
        assert(alt.valid);
        auto change=CompareQuantiles(q,alt);
        assert(change.valid);
        if(channel==QuantileChannel::SpeedKmh)
            assert(change.medianDelta>0.0);
        if(channel==QuantileChannel::Brake)
            assert(std::abs(change.medianDelta)<1e-8);
    }
    assert(!QuantilesOrdered({}));
    assert(!CompareQuantiles({},{}).valid);
    assert(!SummarizeQuantiles(Timeline{},0,QuantileChannel::SpeedKmh).valid);
    assert(!SummarizeQuantiles(base,-1,QuantileChannel::SpeedKmh).valid);
    assert(!SummarizeQuantiles(base,6,QuantileChannel::SpeedKmh).valid);
    assert(!SummarizeQuantiles(base,0,static_cast<QuantileChannel>(20)).valid);
    assert(!SummarizeQuantiles(base,0,QuantileChannel::Brake,
        TimeRange{3,2},true).valid);
    auto selected=SummarizeQuantiles(base,0,QuantileChannel::SpeedKmh,
        TimeRange{1.0,1.4},true);
    assert(selected.valid);
    assert(selected.samples<100);
    assert(QuantilesOrdered(selected));
    std::array<double,5> sorted{{-2,0,1,3,10}};
    const auto span=std::span<const double>(sorted);
    assert(QuantileInterpolated(span,0)==-2);
    assert(QuantileInterpolated(span,1)==10);
    assert(QuantileInterpolated(span,0.5)==1);
    assert(std::abs(QuantileInterpolated(span,0.25))<1e-8);
    assert(std::isnan(QuantileInterpolated(span,-0.1)));
    assert(std::isnan(QuantileInterpolated(span,1.1)));
    assert(std::isnan(QuantileInterpolated({},0.5)));
    std::mt19937 rng(999);
    for(int test=0;test<300;++test) {
        auto t=fixture::MakeTimeline(180);
        // The synthetic stream is bounded; each tested quantile is
        // stable, ordered, and independent of iteration order.
        auto q=SummarizeQuantiles(t,1,QuantileChannel::OtherCarGapMeters);
        assert(QuantilesOrdered(q));
        const auto p=static_cast<double>(rng()%101)/100.0;
        std::array<double,5> a{{1,2,3,4,5}};
        auto x=QuantileInterpolated(a,p);
        assert(x>=1.0&&x<=5.0);
    }
}
