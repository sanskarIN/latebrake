#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioAlerts.h"
#include <cassert>
#include <cmath>
#include <memory>
using namespace latebrake::studio;
int main() {
    auto t=fixture::MakeTimeline(100);
    auto baseline=AnalyzeReplayAlerts(t,0);
    assert(baseline.valid);
    assert(baseline.count>=1);
    for(std::size_t i=0;i<baseline.count;++i)
        assert(ValidReplayAlert(*baseline.At(i),t));
    assert(!AnalyzeReplayAlerts({},0).valid);
    assert(!AnalyzeReplayAlerts(t,6).valid);
    AlertSettings impossible;
    impossible.signalIsAdvisoryOnly=false;
    assert(!AnalyzeReplayAlerts(t,0,impossible).valid);
    Timeline varied;
    for(std::uint64_t i=0;i<150;++i) {
        auto f=fixture::MakeFrame(i+1,0.05*(i+1));
        auto& car=f.cars[0];
        if(i>=15&&i<50)car.brake=0.65;
        if(i>=60&&i<75)car.steering=0.90;
        if(i>=90&&i<105)car.roadConfidence=0.85;
        assert(varied.Record(f).accepted);
    }
    auto alerts=AnalyzeReplayAlerts(varied,0);
    assert(alerts.valid&&alerts.count>0);
    bool braking=false,holding=false,steering=false,road=false;
    for(std::size_t i=0;i<alerts.count;++i) {
        auto& a=*alerts.At(i);
        assert(ValidReplayAlert(a,varied));
        braking|=a.kind==AlertKind::BrakeOnset;
        holding|=a.kind==AlertKind::LongBrakeHold;
        steering|=a.kind==AlertKind::SharpSteering;
        road|=a.kind==AlertKind::LowRoadEvidence;
        assert(!a.officialViolation&&!a.affectsPhysics);
    }
    assert(braking&&holding&&steering&&road);
    auto review=std::make_unique<AlertReview>();
    assert(review->Bind(alerts));
    assert(review->Acknowledge(0,17));
    assert(review->Acknowledged(0));
    assert(!review->Acknowledge(0,18));
    assert(!review->Acknowledge(AlertCapacity,17));
    review->Reset();
    assert(!review->Acknowledged(0));
    return 0;
}
