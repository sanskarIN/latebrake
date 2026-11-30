#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioSessionTrends.h"
#include <cassert>
#include <limits>
#include <memory>
#include <vector>

using namespace latebrake::studio;
static std::unique_ptr<Session> Make(int count,int seed,bool imported=false) {
    auto session=std::make_unique<Session>();
    for(int i=1;i<=count;++i){
        auto frame=fixture::MakeFrame(seed+i,0.05*i);
        for(auto& car:frame.cars){car.throttle=0.2+0.0005*seed;}
        assert(session->Record(frame));
    }
    assert(session->Seal(imported));
    return session;
}
int main() {
    assert(!CompareSelectionEndpoints(-1,3).valid);
    assert(!CompareSelectionEndpoints(2,std::numeric_limits<double>::infinity()).valid);
    auto compare=CompareSelectionEndpoints(10,12);
    assert(compare.valid);
    assert(compare.absoluteChange==2.0);
    assert(compare.percentageChange==20.0);
    assert(!compare.moreIsOfficiallyBetter&&!compare.establishesImprovement);
    auto noSource=std::make_unique<Session>();
    auto a=Make(100,0);
    auto b=Make(125,200);
    auto duplicate=Make(100,0);
    auto imported=Make(110,400,true);
    auto shortRun=Make(5,700);
    const Session* inputs[]={a.get(),nullptr,noSource.get(),shortRun.get(),
        duplicate.get(),b.get(),imported.get()};
    auto result=AnalyzeSelectedSessions(inputs,0);
    assert(result.valid);
    assert(ValidateTrendReport(result));
    assert(result.accepted==3);
    assert(result.selected==7);
    assert(result.omissions==4);
    assert(result.importedDataIncluded);
    assert(result.speed.observations==3);
    assert(result.speedDelta.valid);
    assert(result.At(0)->attempt==17);
    assert(result.At(1)->attempt==17);
    assert(result.At(2)->imported);
    assert(result.At(0)->fingerprint!=result.At(1)->fingerprint);
    assert(!result.At(3));
    assert(!result.evaluatesOfficialLapTime);
    assert(!result.sequencesChronologicallyVerified);
    bool deduplicated=false;
    bool hadNull=false;
    bool hadUnsealed=false;
    for(std::size_t i=0;i<result.omissions;++i) {
        if(result.omitted[i].reason==TrendOmission::Reason::DuplicateSource)deduplicated=true;
        if(result.omitted[i].reason==TrendOmission::Reason::NullSession)hadNull=true;
        if(result.omitted[i].reason==TrendOmission::Reason::Unsealed)hadUnsealed=true;
    }
    assert(deduplicated&&hadNull&&hadUnsealed);
    auto noImported=TrendSettings{};
    noImported.includeImported=false;
    auto withoutImport=AnalyzeSelectedSessions(inputs,2,noImported);
    assert(ValidateTrendReport(withoutImport));
    assert(withoutImport.accepted==2);
    assert(!withoutImport.importedDataIncluded);
    assert(withoutImport.omissions==5);
    assert(!AnalyzeSelectedSessions(inputs,-1).valid);
    assert(!AnalyzeSelectedSessions(inputs,6).valid);
    auto bad=TrendSettings{};bad.minimumRoadConfidence=0.4;
    assert(!AnalyzeSelectedSessions(inputs,0,bad).valid);
    bad={};bad.minimumFrames=MaximumSamples+1;
    assert(!AnalyzeSelectedSessions(inputs,0,bad).valid);
    const Session* one[1]={a.get()};
    auto single=AnalyzeSelectedSessions(one,0);
    assert(ValidateTrendReport(single));
    assert(!single.speedDelta.valid);
    std::vector<const Session*> overflow(30,a.get());
    auto many=AnalyzeSelectedSessions(overflow,0);
    assert(many.valid);
    assert(many.accepted==1);
    assert(many.totalDropped>0);
    assert(ValidateTrendReport(many));
    for(int slot=0;slot<6;++slot){
        auto multi=AnalyzeSelectedSessions(inputs,slot);
        assert(ValidateTrendReport(multi));
        for(std::size_t i=0;i<multi.accepted;++i)
            assert(multi.At(i)->focus==slot);
    }
    auto forged=result;
    forged.sessions[1].isOfficialPerformance=true;
    assert(!ValidateTrendReport(forged));
    forged=result;forged.provesSessionAuthenticity=true;
    assert(!ValidateTrendReport(forged));
    forged=result;forged.sessions[0].brakingFraction=1.5;
    assert(!ValidateTrendReport(forged));
}
