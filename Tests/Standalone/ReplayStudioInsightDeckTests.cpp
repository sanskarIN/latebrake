#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioInsightDeck.h"
#include <cassert>
#include <cmath>
using namespace latebrake::studio;
int main() {
    assert(!MakeInsightDeck(Timeline{},0).valid);
    assert(!MakeInsightDeck(fixture::MakeTimeline(),-1).valid);
    assert(!MakeInsightDeck(fixture::MakeTimeline(),6).valid);
    auto t=fixture::MakeTimeline(160);
    const auto basic=MakeInsightDeck(t,0);
    assert(basic.valid);
    assert(basic.attempt==17);
    assert(basic.count>=2);
    assert(basic.count<=MaximumInsights);
    assert(basic.advisoryOnly);
    assert(!basic.controlsGameplay);
    assert(!basic.At(basic.count));
    for(std::size_t i=0;i<basic.count;++i) {
        assert(ValidInsight(*basic.At(i)));
        assert(basic.At(i)->slot==0);
        assert(basic.At(i)->evidenceSamples>0);
        if(i>0)assert(basic.At(i-1)->priority>=basic.At(i)->priority);
    }
    InsightNavigation navigation;
    assert(!NavigateInsights(navigation,basic,1,1,false,true));
    assert(!NavigateInsights(navigation,basic,1,1,true,false));
    assert(!NavigateInsights(navigation,basic,0,1,true,true));
    assert(NavigateInsights(navigation,basic,1,1,true,true));
    assert(navigation.valid&&navigation.attempt==17);
    const auto old=navigation.selected;
    assert(!NavigateInsights(navigation,basic,1,1,true,true));
    assert(navigation.selected==old);
    assert(NavigateInsights(navigation,basic,-1,2,true,true));
    assert(navigation.selected==0);
    InsightDeck another=basic;
    another.attempt=999;
    assert(!NavigateInsights(navigation,another,1,3,true,true));
    Timeline rich;
    for(int i=1;i<=100;++i) {
        auto f=fixture::MakeFrame(i,i*0.05);
        auto& c=f.cars[0];
        c.velocity={400,0,0};
        if(i>=15&&i<=50){c.brake=0.7;c.throttle=0.5;}
        if(i>=51&&i<=75){c.steering=0.9;c.throttle=0.7;}
        assert(rich.Record(f).accepted);
    }
    const auto details=MakeInsightDeck(rich,0);
    assert(details.valid);
    assert(details.count>basic.count);
    bool overlap=false;
    bool brakes=false;
    bool steering=false;
    for(std::size_t i=0;i<details.count;++i) {
        const auto& e=*details.At(i);
        if(e.kind==InsightKind::OverlappingPedals)overlap=true;
        if(e.kind==InsightKind::HeavyBraking)brakes=true;
        if(e.kind==InsightKind::SteeringLoad)steering=true;
    }
    assert(overlap&&brakes&&steering);
    auto shortT=fixture::MakeTimeline(12);
    auto shortDeck=MakeInsightDeck(shortT,0);
    assert(shortDeck.valid);
    bool limited=false;
    for(std::size_t i=0;i<shortDeck.count;++i)
        if(shortDeck.At(i)->kind==InsightKind::EvidenceInsufficient)limited=true;
    assert(limited);
    assert(!ValidInsight(Insight{}));
}
