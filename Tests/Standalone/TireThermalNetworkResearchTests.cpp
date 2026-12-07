#include "Physics/TireThermalNetworkResearch.h"
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <limits>
using namespace LateBrake::PhysicsResearch;
#define CHECK(e) do{if(!(e)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#e);std::abort();}}while(false)
static bool Near(double a,double b,double t=1e-8){return std::abs(a-b)<=t*(1+std::abs(a)+std::abs(b));}
static std::uint64_t rng=1207;
static double U(){rng=rng*6364136223846793005ULL+1;return static_cast<double>(rng>>11)*0x1p-53;}
int main(){
    ThermalNetworkParameters p{};ThermalNetworkState s{};ThermalNetworkInput u{};u.seconds=1;
    auto a=AdvanceThermalNetwork(p,s,u);CHECK(a.valid&&a.next.kelvin==s.kelvin&&Near(a.pressureAbsoluteKpa,310));
    u.physicalSlipJ=1000;CHECK(!AdvanceThermalNetwork(p,s,u).valid);u.contact=true;
    a=AdvanceThermalNetwork(p,s,u);CHECK(a.valid&&a.next.kelvin[0]>s.kelvin[0]&&a.next.kelvin[1]>s.kelvin[1]);
    auto closed=p;closed.treadRoad=closed.treadAir=closed.carcassAir=0;
    a=AdvanceThermalNetwork(closed,s,u);CHECK(a.valid&&Near(a.energyChangeJ,1000));
    s.kelvin={400,350,300};u.physicalSlipJ=0;
    auto wet=u;wet.wetCoolingScale=3;
    auto d=AdvanceThermalNetwork(p,s,u),w=AdvanceThermalNetwork(p,s,wet);
    CHECK(d.valid&&w.valid&&w.next.kelvin[0]<d.next.kelvin[0]);
    CHECK(w.roadLossJ>d.roadLossJ&&d.pressureAbsoluteKpa>310);
    auto bad=u;bad.seconds=std::numeric_limits<double>::quiet_NaN();CHECK(!AdvanceThermalNetwork(p,s,bad).valid);
    auto badp=p;badp.capacity[2]=0;CHECK(!AdvanceThermalNetwork(badp,s,u).valid);
    // Passive maximum principle with extremely stiff conductances.
    auto stiff=p;stiff.treadCarcass=stiff.carcassGas=stiff.treadRoad=stiff.treadAir=stiff.carcassAir=1e6;
    u.seconds=10;a=AdvanceThermalNetwork(stiff,s,u);CHECK(a.valid);
    for(double t:a.next.kelvin)CHECK(t>=293.15&&t<=400);
    double worst=0;
    for(int i=0;i<30000;++i){
        ThermalNetworkState q{{250+U()*300,250+U()*300,250+U()*300}};
        ThermalNetworkInput f{1e-6+U()*9.9,250+U()*100,250+U()*100,1+U()*9,U()*20000,U()*10000,U(),true};
        auto r=AdvanceThermalNetwork(p,q,f);CHECK(r.valid);
        const auto& n=r.next.kelvin;
        CHECK(Near(p.capacity[0]*(n[0]-q.kelvin[0]),f.treadSlipFraction*f.physicalSlipJ-r.treadToCarcassJ-r.roadLossJ-f.seconds*p.treadAir*(n[0]-f.airKelvin)));
        CHECK(Near(p.capacity[1]*(n[1]-q.kelvin[1]),(1-f.treadSlipFraction)*f.physicalSlipJ+f.brakeTransferJ+r.treadToCarcassJ-r.carcassToGasJ-f.seconds*p.carcassAir*(n[1]-f.airKelvin)));
        CHECK(Near(p.capacity[2]*(n[2]-q.kelvin[2]),r.carcassToGasJ));
        CHECK(Near(r.pressureAbsoluteKpa,p.referenceAbsoluteKpa*n[2]/p.referenceKelvin));
        worst=std::max(worst,std::abs(r.energyResidualJ));
    }
    // Isolated relaxation conserves total energy and approaches weighted mean.
    s.kelvin={450,300,250};const auto initial=s;
    u.seconds=.1;u.physicalSlipJ=0;u.brakeTransferJ=0;
    for(int i=0;i<100000;++i){auto r=AdvanceThermalNetwork(closed,s,u);CHECK(r.valid);s=r.next;}
    double expected=0,cap=0;for(std::size_t i=0;i<3;++i){expected+=p.capacity[i]*initial.kelvin[i];cap+=p.capacity[i];}
    for(double t:s.kelvin)CHECK(Near(t,expected/cap,1e-6));
    auto run=[&](int n){ThermalNetworkState x=initial;auto f=u;f.seconds=10.0/n;f.physicalSlipJ=10000.0/n;for(int i=0;i<n;++i){auto r=AdvanceThermalNetwork(p,x,f);CHECK(r.valid);x=r.next;}return x;};
    auto ref=run(10000),coarse=run(10),fine=run(100);
    CHECK(std::abs(fine.kelvin[0]-ref.kelvin[0])<std::abs(coarse.kelvin[0]-ref.kelvin[0]));
    std::printf("30000 thermal scenarios; 100000 relaxation steps; max residual %.12g J\n",worst);
}
