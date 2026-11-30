#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioControlBalance.h"
#include <cassert>
#include <cmath>
#include <limits>
using namespace latebrake::studio;
static Timeline Build(bool overlap) {
    Timeline frames;
    for(int i=1;i<=120;++i) {
        auto f=fixture::MakeFrame(i,i*0.05);
        auto& c=f.cars[0];
        c.velocity={300.0,0.0,0.0};
        if(i>=20&&i<40)c.throttle=0.6;
        if(i>=40&&i<60){c.brake=0.7;if(overlap)c.throttle=0.5;}
        if(i>=60&&i<80){c.throttle=0.6;c.steering=0.8;}
        if(i>=80&&i<100)c.brake=0.6;
        assert(frames.Record(f).accepted);
    }
    return frames;
}
int main() {
    auto baseline=AnalyzeControlBalance(Build(false),0);
    auto other=AnalyzeControlBalance(Build(true),0);
    assert(baseline.valid&&other.valid);
    assert(baseline.totalSamples==120);
    assert(baseline.observedSeconds>5.9);
    assert(baseline.acceptedEpisodes>=5);
    assert(baseline.Share(ControlMode::Coasting)>0);
    assert(baseline.Share(ControlMode::Throttle)>0);
    assert(baseline.Share(ControlMode::Braking)>0);
    assert(baseline.Share(ControlMode::SteeringLoad)>0);
    assert(baseline.Share(ControlMode::Simultaneous)==0.0);
    assert(other.Share(ControlMode::Simultaneous)>0.0);
    double total=0.0;
    for(int i=0;i<static_cast<int>(ControlModes);++i)
        total+=baseline.Share(static_cast<ControlMode>(i));
    assert(std::abs(total-1.0)<1e-8);
    for(std::size_t i=0;i<baseline.acceptedEpisodes;++i) {
        const auto* e=baseline.At(i);
        assert(e&&e->valid);
        assert(e->slot==0&&e->attempt==17);
        assert(e->endSeconds>e->startSeconds);
        assert(e->observedSeconds>0);
        assert(e->lastFrame>=e->firstFrame);
        assert(!e->impliesWheelLock);
        assert(!e->officialDriverPenalty);
    }
    assert(!baseline.At(baseline.acceptedEpisodes));
    const auto diff=CompareControlBalance(baseline,other);
    assert(diff.valid);
    assert(diff.slot==0);
    assert(diff.simultaneousSecondsDelta>0.0);
    assert(!diff.verifiesDriverSkill);
    assert(!CompareControlBalance({},other).valid);
    assert(!AnalyzeControlBalance(Timeline{},0).valid);
    assert(!AnalyzeControlBalance(Build(false),-1).valid);
    assert(!AnalyzeControlBalance(Build(false),6).valid);
    assert(!AnalyzeControlBalance(Build(false),0,{},TimeRange{2.0,1.0},true).valid);
    auto bad=ControlSettings{};
    bad.brakeThreshold=std::numeric_limits<double>::quiet_NaN();
    assert(!bad.Valid());
    assert(!AnalyzeControlBalance(Build(false),0,bad).valid);
    auto exact=AnalyzeControlBalance(Build(false),0,{},TimeRange{2.1,3.3},true);
    assert(exact.valid);
    assert(exact.observedSeconds<baseline.observedSeconds);
    auto one=fixture::MakeFrame(1,0.05).cars[0];
    assert(ClassifyControl(one)==ControlMode::Coasting);
    one.throttle=0.5;
    assert(ClassifyControl(one)==ControlMode::Throttle);
    one.brake=0.5;
    assert(ClassifyControl(one)==ControlMode::Simultaneous);
    one.throttle=0;
    assert(ClassifyControl(one)==ControlMode::Braking);
    one.brake=0;
    one.steering=0.8;
    one.throttle=0.5;
    one.velocity={300,0,0};
    assert(ClassifyControl(one)==ControlMode::SteeringLoad);
    one.roadConfidence=0;
    assert(ClassifyControl(one)==ControlMode::Other);
}
