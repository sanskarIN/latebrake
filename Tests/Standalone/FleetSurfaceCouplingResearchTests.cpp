#include "Physics/FleetSurfaceCouplingResearch.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace LateBrake::PhysicsResearch;
using namespace LateBrake::TrackResearch;
#define CHECK(e) do{if(!(e)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#e);std::abort();}}while(false)
static bool Near(double a,double b,double t=1e-9){return std::abs(a-b)<=t*(1+std::abs(a)+std::abs(b));}
int main(){
    FleetSurfaceState<6,16> state{};
    std::array<SharedChassisParameters,6> params{};
    std::array<SharedChassisInput,6> inputs{};
    std::array<SurfaceWheelRoute<16>,6> routes{};
    std::array<SurfaceCellInput,16> surface{};
    RubberParameters rubber{};
    for(auto& c:surface)c.areaM2=100;
    for(std::size_t i=0;i<6;++i){
        state.vehicles[i].chassis.vx=10;
        state.vehicles[i].chassis.spinRadS.fill(50);
        for(std::size_t j=0;j<4;++j){inputs[i].wheel[j]={0,3500,0,20,true};routes[i].cell[j]=i;}
    }
    const auto first=AdvanceFleetSurface(state,rubber,params,inputs,routes,surface,.005);
    CHECK(first.valid&&first.totalPhysicalJ>0&&first.totalNumericalJ>0);
    double sum=0,nums=0;
    for(const auto& c:first.contacts){sum+=c.physicalDissipationJ;nums+=c.numericalDissipationJ;}
    CHECK(Near(sum,first.totalPhysicalJ)&&Near(nums,first.totalNumericalJ));
    for(std::size_t i=0;i<6;++i){
        const auto expected=AdvanceRubber(rubber,state.track.cells[i],{first.physicalEnergyJ[i]/(.005*surface[i].areaM2),0,0},.005);
        CHECK(expected.valid&&expected.next.rubber==first.next.track.cells[i].rubber);
        CHECK(first.next.track.cells[i].rubber>0&&first.appliedFriction[i]==1);
    }
    CHECK(first.next.track.cells[15].rubber==0);
    auto invalid=routes;invalid[5].cell[3]=16;
    CHECK(!AdvanceFleetSurface(state,rubber,params,inputs,invalid,surface,.005).valid);
    auto bad=surface;bad[15].areaM2=0;
    CHECK(!AdvanceFleetSurface(state,rubber,params,inputs,routes,bad,.005).valid);
    CHECK(state.track.cells[0].rubber==0);
    auto dry=state,wet=state;dry.track.cells[0].rubber=wet.track.cells[0].rubber=.6;
    auto rainy=surface;rainy[0].wetness=1;rainy[0].rainMmPerHour=200;
    auto d=AdvanceFleetSurface(dry,rubber,params,inputs,routes,surface,.005);
    auto w=AdvanceFleetSurface(wet,rubber,params,inputs,routes,rainy,.005);
    CHECK(d.valid&&w.valid&&d.appliedFriction[0]>w.appliedFriction[0]);
    CHECK(w.next.track.cells[0].rubber<wet.track.cells[0].rubber);
    // Airborne routes cannot deposit energy. Unused cells still age and wash.
    auto airborne=inputs;auto airRoutes=routes;
    airborne[0].wheel[0]={};airRoutes[0].cell[0]=16;
    auto a=AdvanceFleetSurface(state,rubber,params,airborne,airRoutes,surface,.005);
    CHECK(a.valid&&a.contacts[0].wheel[0].physicalDissipationJ==0);
    CHECK(!AdvanceFleetSurface(state,rubber,params,airborne,routes,surface,.005).valid);
    // Repeated coupled updates, independent per-cell energy reconciliation.
    double total=0;
    for(int t=0;t<2000;++t){
        if(t==1000)surface[0].wetness=1;
        const auto r=AdvanceFleetSurface(state,rubber,params,inputs,routes,surface,.005);
        CHECK(r.valid);double ledger=0;
        for(const auto& c:r.contacts)ledger+=c.physicalDissipationJ;
        CHECK(Near(ledger,r.totalPhysicalJ));total+=ledger;
        state=r.next;
    }
    CHECK(total>0&&state.track.cells[1].rubber>state.track.cells[0].rubber);
    std::printf("12000 coupled vehicle ticks; 32000 cell updates; %.9g J reconciled physical contact energy\n",total);
}
