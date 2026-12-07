#include "Physics/QuarterCarMidpointResearch.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <random>

using namespace LateBrake::PhysicsResearch;
#define REQUIRE(x) do { if (!(x)) { std::fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x); std::abort(); } } while(false)
static void CheckEnergy(const QuarterCarResult& r) {
    REQUIRE(r.valid && !r.contactLost);
    const double scale = 1+r.startEnergyJ+r.endEnergyJ+r.suspensionHeatJ+r.tireHeatJ+std::abs(r.roadWorkJ)+std::abs(r.bodyWorkJ);
    REQUIRE(std::abs(r.energyResidualJ) < 1e-9*scale);
    REQUIRE(r.suspensionHeatJ >= 0 && r.tireHeatJ >= 0);
    REQUIRE(r.startNormalN >= 0 && r.midpointNormalN >= 0 && r.endNormalN >= 0);
}
static QuarterCarState Run(double dt, int steps, QuarterCarParameters p) {
    QuarterCarState s{.02,0,0,0};
    for(int i=0;i<steps;++i) {
        auto r=AdvanceQuarterCar(p,s,{dt,0,0,0}); CheckEnergy(r); s=r.next;
    }
    return s;
}
int main() {
    QuarterCarParameters p;
    auto rest=AdvanceQuarterCar(p,{}, {.01,0,0,0}); CheckEnergy(rest);
    REQUIRE(rest.next.sprungMeters == 0 && rest.next.unsprungMeters == 0);
    REQUIRE(rest.midpointNormalN == (p.sprungMassKg+p.unsprungMassKg)*p.gravityMps2);
    auto moving=AdvanceQuarterCar(p,{.1,.1,.2,.2},{.01,.1,.2,0}); CheckEnergy(moving);
    REQUIRE(std::abs(moving.next.sprungMps-.2)<1e-12 && std::abs(moving.next.unsprungMps-.2)<1e-12);
    auto loss=AdvanceQuarterCar(p,{0,.1,0,0},{.01,0,0,0});
    REQUIRE(!loss.valid && loss.contactLost);
    REQUIRE(!AdvanceQuarterCar(p,{}, {0,0,0,0}).valid);
    REQUIRE(!AdvanceQuarterCar(p,{}, {.1,0,0,0}).valid);
    REQUIRE(!AdvanceQuarterCar(p,{}, {.01,0,std::numeric_limits<double>::infinity(),0}).valid);
    auto bad=p; bad.unsprungMassKg=0;
    REQUIRE(!AdvanceQuarterCar(bad,{}, {.01,0,0,0}).valid);
    // A stiff tire and large stable step retain non-increasing energy when unforced.
    p.tireSpringNPerM=1e7; p.damperNsPerM=4000;
    QuarterCarState s{.0001,0,0,0};
    for(int i=0;i<1000;++i) {
        auto r=AdvanceQuarterCar(p,s,{.05,0,0,0}); CheckEnergy(r);
        REQUIRE(r.endEnergyJ <= r.startEnergyJ+1e-10); s=r.next;
    }
    p={}; p.damperNsPerM=0; p.tireDamperNsPerM=0;
    s={.01,0,0,0}; double start=0;
    for(int i=0;i<20000;++i) {
        auto r=AdvanceQuarterCar(p,s,{.002,0,0,0}); CheckEnergy(r);
        if(i==0) start=r.startEnergyJ;
        REQUIRE(std::abs(r.endEnergyJ-start)<1e-8); s=r.next;
    }
    p={};
    const auto coarse=Run(.01,100,p), fine=Run(.005,200,p), reference=Run(.0001,10000,p);
    auto error=[&](QuarterCarState a){return std::hypot(a.sprungMeters-reference.sprungMeters,a.unsprungMeters-reference.unsprungMeters);};
    REQUIRE(error(fine)<error(coarse)*.35);
    // Road and body work under deterministic varying forcing, 120 seconds.
    s={}; double road=0; double heat=0, work=0, residual=0;
    for(int i=0;i<120000;++i) {
        const double t=i*.001, target=.003*std::sin(17*(t+.001));
        auto r=AdvanceQuarterCar(p,s,{.001,road,(target-road)/.001,80*std::sin(t*5)});
        CheckEnergy(r); road=target; s=r.next;
        heat+=r.suspensionHeatJ+r.tireHeatJ; work+=r.roadWorkJ+r.bodyWorkJ; residual+=r.energyResidualJ;
        REQUIRE(std::abs((r.endEnergyJ+heat)-work)<1e-6*(1+std::abs(work)));
    }
    REQUIRE(heat>0 && std::abs(residual)<1e-6);
    std::mt19937 rng(9172);
    std::uniform_real_distribution<double> disp(-.002,.002), speed(-.1,.1), force(-200,200), dt(.0001,.02);
    int valid=0, unloaded=0;
    for(int i=0;i<10000;++i) {
        QuarterCarState q{disp(rng),disp(rng),speed(rng),speed(rng)};
        QuarterCarInput u{dt(rng),disp(rng),speed(rng),force(rng)};
        auto r=AdvanceQuarterCar(p,q,u);
        if(r.valid) { CheckEnergy(r); ++valid; }
        else { REQUIRE(r.contactLost); ++unloaded; }
    }
    REQUIRE(valid>9000);
    std::printf("PASS: 120000 forced steps, 20000 undamped steps, 1000 stiff steps, 10000 randomized cases (%d valid, %d unloaded); energy and convergence checks\n",valid,unloaded);
}
