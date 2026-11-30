#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioSignal.h"
#include <cassert>
#include <cmath>
using namespace latebrake::studio;
int main() {
    auto t=fixture::MakeTimeline(160);
    auto speed=BuildSignal(t,0,SignalChannel::SpeedKmh);
    assert(speed.valid&&speed.count==160);
    assert(std::abs(speed.mean-3.6)<1e-9);
    assert(speed.sourceGaps==0&&speed.coverageSeconds>7.0);
    for(std::size_t i=0;i<speed.count;++i)
        assert(std::abs(speed.points[i].smoothed-3.6)<1e-8);
    auto steering=BuildSignal(t,0,SignalChannel::SteeringRate);
    assert(steering.valid&&steering.count==159);
    assert(std::abs(steering.mean)<1e-9);
    auto braking=BuildSignal(t,0,SignalChannel::BrakingInput);
    assert(braking.valid&&braking.mean==0);
    auto correlation=CompareSignals(t,0,SignalChannel::SteeringInput,
        SignalChannel::BrakingInput);
    assert(correlation.valid&&correlation.pearson==0.0);
    assert(!correlation.impliesCausation);
    auto invalid=BuildSignal(t,6,SignalChannel::SpeedKmh);
    assert(!invalid.valid);
    assert(!BuildSignal(t,0,SignalChannel::SpeedKmh,{},false,13).valid);
    assert(!BuildSignal(t,0,SignalChannel::BrakeRate,{0.01,0.02},true).valid);
    Timeline varying;
    for(int n=0;n<120;++n) {
        auto f=fixture::MakeFrame(static_cast<std::uint64_t>(n+1),0.05*(n+1));
        f.cars[0].brake=(n%40)>=10&&n%40<20?1.0:0.0;
        f.cars[0].throttle=1.0-f.cars[0].brake;
        f.cars[0].steering=(n%6)/6.0;
        assert(varying.Record(f).accepted);
    }
    auto observed=BuildSignal(varying,0,SignalChannel::BrakingInput);
    assert(observed.valid&&observed.crossings==3);
    assert(observed.maximum==1.0&&observed.minimum==0.0);
    correlation=CompareSignals(varying,0,SignalChannel::BrakingInput,
        SignalChannel::ThrottleInput);
    assert(correlation.valid&&correlation.pearson<-0.99);
    auto x=BuildSignal(varying,0,SignalChannel::SteeringRate);
    assert(x.valid&&x.maximum>0);
    auto y=BuildSignal(varying,0,SignalChannel::ThrottleRate);
    assert(y.valid&&y.minimum<0);
    auto slip=BuildSignal(varying,0,SignalChannel::ObservedLateralSlipRatio);
    assert(slip.valid);
    return 0;
}
