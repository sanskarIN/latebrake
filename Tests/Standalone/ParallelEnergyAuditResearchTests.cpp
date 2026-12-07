#include "Physics/ParallelScenarioBatchResearch.h"
#include "Physics/QuarterCarMidpointResearch.h"
#include "Telemetry/SimulationEnergyAuditResearch.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace LateBrake::PhysicsResearch;
using namespace LateBrake::TelemetryResearch;
#define CHECK(e) do{if(!(e)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#e);std::abort();}}while(false)
struct Case {double spring=32000,damper=2800,force=100;};
struct Result {double height=0,energy=0,heat=0,residual=0;};
static ScenarioOutcome<Result> Evaluate(const Case& c,std::size_t) noexcept {
    QuarterCarParameters p{};p.springNPerM=c.spring;p.damperNsPerM=c.damper;
    QuarterCarState s{};EnergyAudit audit{};
    for(std::uint64_t tick=0;tick<4000;++tick){
        QuarterCarInput u{};u.seconds=.002;u.bodyForceN=c.force*std::sin(static_cast<double>(tick)*.01);
        const auto r=AdvanceQuarterCar(p,s,u);if(!r.valid)return {};
        const auto a=AppendEnergyTick(audit,{tick,r.startEnergyJ,r.endEnergyJ,r.roadWorkJ+r.bodyWorkJ,r.suspensionHeatJ+r.tireHeatJ,0,0});
        if(a.status!=EnergyAuditStatus::Accepted)return {};
        audit=a.next;s=r.next;
    }
    return {true,{s.sprungMeters,audit.finalJ,audit.physical.Total(),EnergyAuditBalance(audit)}};
}
int main(){
    EnergyAudit a{};const EnergyTick t{10,100,95,3,5,2,1};
    auto x=AppendEnergyTick(a,t);CHECK(x.status==EnergyAuditStatus::Accepted&&x.next.accepted==1);a=x.next;
    CHECK(EnergyAuditBalance(a)==0);
    auto bad=t;bad.tick=12;bad.beforeJ=95;bad.afterJ=90;
    x=AppendEnergyTick(a,bad);CHECK(x.status==EnergyAuditStatus::TickDiscontinuity&&x.next.accepted==1);
    bad.tick=11;bad.beforeJ=100;CHECK(AppendEnergyTick(a,bad).status==EnergyAuditStatus::EnergyDiscontinuity);
    bad.beforeJ=95;bad.afterJ=91;CHECK(AppendEnergyTick(a,bad).status==EnergyAuditStatus::BalanceFailure);
    bad.afterJ=90;bad.physicalLossJ=-1;CHECK(AppendEnergyTick(a,bad).status==EnergyAuditStatus::InvalidInput);
    bad.physicalLossJ=5;bad.externalWorkJ=std::numeric_limits<double>::quiet_NaN();CHECK(AppendEnergyTick(a,bad).status==EnergyAuditStatus::InvalidInput);
    auto corrupt=a;corrupt.accepted=2;CHECK(AppendEnergyTick(corrupt,t).status==EnergyAuditStatus::InvalidHistory);
    EnergyAudit nearMax{};auto end=t;end.tick=std::numeric_limits<std::uint64_t>::max();
    x=AppendEnergyTick(nearMax,end);CHECK(x.status==EnergyAuditStatus::Accepted);
    end.tick=0;CHECK(AppendEnergyTick(x.next,end).status==EnergyAuditStatus::TickDiscontinuity);
    // Cancellation-resistant accumulation and explicitly separated loss buckets.
    EnergyAudit sum{};
    for(std::uint64_t i=0;i<100000;++i){
        const auto r=AppendEnergyTick(sum,{i,100,100,3e-5,1e-5,1e-5,1e-5});
        CHECK(r.status==EnergyAuditStatus::Accepted);sum=r.next;
    }
    CHECK(std::abs(sum.work.Total()-3)<1e-12&&std::abs(sum.physical.Total()-1)<1e-12);
    CHECK(std::abs(sum.numerical.Total()-1)<1e-12&&std::abs(sum.collision.Total()-1)<1e-12);
    CHECK(std::abs(EnergyAuditBalance(sum))<1e-12);
    std::array<Case,96> cases{};
    for(std::size_t i=0;i<cases.size();++i){const double j=static_cast<double>(i);cases[i]={24000+140*j,1800+15*j,50+2*j};}
    const auto begin=std::chrono::steady_clock::now();
    const auto serial=RunParallelScenarios<Result>(cases,1,Evaluate);
    const auto middle=std::chrono::steady_clock::now();
    const auto parallel=RunParallelScenarios<Result>(cases,4,Evaluate);
    const auto finish=std::chrono::steady_clock::now();
    CHECK(serial.valid&&parallel.valid&&parallel.workersUsed==4);
    double worst=0;
    for(std::size_t i=0;i<cases.size();++i){const auto& p=parallel.results[i].value;const auto& s=serial.results[i].value;
        CHECK(p.height==s.height&&p.energy==s.energy&&p.heat==s.heat&&p.residual==s.residual);
        CHECK(std::abs(p.residual)<1e-6);worst=std::max(worst,std::abs(p.residual));}
    auto broken=cases;broken[9].spring=0;broken[4].spring=0;
    const auto failure=RunParallelScenarios<Result>(broken,8,Evaluate);
    CHECK(!failure.valid&&failure.firstFailed==4&&!failure.results[9].valid&&failure.results[95].valid);
    CHECK(!RunParallelScenarios<Result>(cases,0,Evaluate).valid);
    CHECK(!RunParallelScenarios<Result>(cases,65,Evaluate).valid);
    std::printf("96 scenarios x 4000 steps, exact serial/parallel comparison; 100000 ledger records; residual %.12g J; serial %.3f ms, parallel %.3f ms\n",worst,
        std::chrono::duration<double,std::milli>(middle-begin).count(),std::chrono::duration<double,std::milli>(finish-middle).count());
}
