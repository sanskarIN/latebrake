#include "Physics/FixedTickFleetResearch.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace LateBrake::PhysicsResearch;
#define CHECK(e) do{if(!(e)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#e);std::abort();}}while(false)
static bool Near(double a,double b,double t=1e-9){return std::abs(a-b)<=t*(1+std::abs(a)+std::abs(b));}
int main(){
    SharedChassisParameters p{};SharedChassisInput u{};u.seconds=.01;
    FleetVehicle v{};v.pose.headingRad=std::numbers::pi/2;v.chassis.vx=20;
    auto a=AdvanceFleetVehicle(p,v,u);CHECK(a.valid&&Near(a.next.pose.xM,0)&&Near(a.next.pose.yM,.2));
    v.chassis.yawRadS=1;v.pose.headingRad=std::numbers::pi-.001;
    a=AdvanceFleetVehicle(p,v,u);CHECK(a.valid&&a.next.pose.headingRad<0);
    CHECK(Near(shared_contact_detail::Energy(p,a.next.chassis),a.contact.endEnergyJ));
    CHECK(Near(std::hypot(a.next.chassis.vx,a.next.chassis.vy),20));
    FixedTickParameters clock{};FixedTickFleetState<6> s{};
    std::array<SharedChassisParameters,6> params{};
    std::array<SharedChassisInput,6> commands{};
    for(std::size_t i=0;i<6;++i){const double index=static_cast<double>(i);
        s.vehicles[i].pose.xM=10*index;s.vehicles[i].chassis.vx=10+index;
        s.vehicles[i].chassis.spinRadS.fill((10+index)/.32);
        for(auto& w:commands[i].wheel)w={0,3500,1,0,true};
        commands[i].wheel[2].shaftTorqueNm=40;commands[i].wheel[3].shaftTorqueNm=40;
        commands[i].wheel[0].steerRad=.03;commands[i].wheel[1].steerRad=.03;
    }
    const auto initial=s;double loss=0,work=0;
    for(int i=0;i<1000;++i){auto r=AdvanceFixedTickFleet(clock,s,params,commands,20'000'000);
        CHECK(r.valid&&!r.blocked&&r.completedTicks==4);s=r.next;
        for(std::size_t j=0;j<6;++j){loss+=r.physicalDissipationJ[j]+r.numericalDissipationJ[j];work+=r.externalWorkJ[j];}}
    CHECK(s.clock.completedTicks==4000&&s.clock.debtNs==0);
    double energyChange=0;for(std::size_t j=0;j<6;++j)energyChange+=shared_contact_detail::Energy(params[j],s.vehicles[j].chassis)-shared_contact_detail::Energy(params[j],initial.vehicles[j].chassis);
    CHECK(Near(energyChange,work-loss,1e-7));
    auto replay=initial;
    for(int i=0;i<500;++i){auto r=AdvanceFixedTickFleet(clock,replay,params,commands,40'000'000);CHECK(r.valid&&!r.blocked);replay=r.next;}
    for(std::size_t j=0;j<6;++j){CHECK(replay.vehicles[j].pose.xM==s.vehicles[j].pose.xM);CHECK(replay.vehicles[j].chassis.spinRadS==s.vehicles[j].chassis.spinRadS);}
    // Force a failure after one successful tick by reaching the bounded pose limit.
    FixedTickFleetState<2> edge{};std::array<SharedChassisParameters,2> ep{};std::array<SharedChassisInput,2> eu{};
    edge.vehicles[0].chassis.vx=20;edge.vehicles[1].pose.xM=1e8-.15;edge.vehicles[1].chassis.vx=20;
    auto r=AdvanceFixedTickFleet(clock,edge,ep,eu,15'000'000);
    CHECK(r.valid&&r.blocked&&r.blockedVehicle==1&&r.completedTicks==1&&r.next.clock.debtNs==10'000'000);
    CHECK(Near(r.next.vehicles[0].pose.xM,.1));
    eu[1].wheel[0].normalN=1;CHECK(!AdvanceFixedTickFleet(clock,edge,ep,eu,15'000'000).valid);
    eu[1].wheel[0].normalN=0;edge.vehicles[1].pose.xM=std::numeric_limits<double>::quiet_NaN();
    CHECK(!AdvanceFixedTickFleet(clock,edge,ep,eu,0).valid);
    auto invalid=clock;invalid.tickNs=60'000'000;CHECK(!AdvanceFixedTickFleet(invalid,initial,params,commands,0).valid);
    std::printf("24000 vehicle ticks; exact frame partition replay; fleet energy residual %.12g J; atomic failure recovery\n",energyChange-work+loss);
}
