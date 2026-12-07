#include "Physics/CollisionFleetResearch.h"
#include <cstdio>
#include <cstdlib>
using namespace LateBrake::PhysicsResearch;
#define CHECK(e) do{if(!(e)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#e);std::abort();}}while(false)
static bool Near(double a,double b,double t=1e-8){return std::abs(a-b)<=t*(1+std::abs(a)+std::abs(b));}
int main(){
    FixedTickParameters clock{};FixedTickFleetState<6> s{};
    std::array<SharedChassisParameters,6> p{};
    std::array<SharedChassisInput,6> u{};
    std::array<double,6> radii{};radii.fill(1);
    DiskCollisionParameters collision{.5,128};
    for(std::size_t i=0;i<6;++i){const double index=static_cast<double>(i);
        s.vehicles[i].pose.xM=4*index;s.vehicles[i].chassis.vx=5*(6-index);}
    const auto start=s;double loss=0;std::uint64_t events=0;
    for(int i=0;i<250;++i){const auto a=AdvanceCollisionFleet(clock,s,p,u,radii,collision,20'000'000);
        CHECK(a.valid&&!a.blocked&&a.completedTicks==4);s=a.next;events+=a.events;loss+=a.collisionLossJ;
        CHECK(a.tirePhysicalJ==0&&a.tireNumericalJ==0&&a.externalWorkJ==0);
    }
    CHECK(events>0&&loss>0&&s.clock.completedTicks==1000);
    double before=0,after=0,momentum=0,finalMomentum=0;
    for(std::size_t i=0;i<6;++i){before+=shared_contact_detail::Energy(p[i],start.vehicles[i].chassis);
        after+=shared_contact_detail::Energy(p[i],s.vehicles[i].chassis);
        momentum+=p[i].massKg*start.vehicles[i].chassis.vx;finalMomentum+=p[i].massKg*s.vehicles[i].chassis.vx;}
    CHECK(Near(before-after,loss)&&Near(momentum,finalMomentum));
    auto replay=start;
    for(int i=0;i<125;++i){const auto a=AdvanceCollisionFleet(clock,replay,p,u,radii,collision,40'000'000);CHECK(a.valid&&!a.blocked);replay=a.next;}
    for(std::size_t i=0;i<6;++i){CHECK(replay.vehicles[i].pose.xM==s.vehicles[i].pose.xM);CHECK(replay.vehicles[i].chassis.vx==s.vehicles[i].chassis.vx);}
    auto invalid=start;invalid.vehicles[1].pose.xM=1;
    const auto blocked=AdvanceCollisionFleet(clock,invalid,p,u,radii,collision,20'000'000);
    CHECK(blocked.valid&&blocked.blocked&&blocked.completedTicks==0&&blocked.next.clock.debtNs==20'000'000);
    CHECK(blocked.next.vehicles[0].pose.xM==invalid.vehicles[0].pose.xM);
    auto bad=radii;bad[0]=0;CHECK(!AdvanceCollisionFleet(clock,start,p,u,bad,collision,0).valid);
    // Combined tire and impact ledger under nonzero steering and shaft work.
    auto powered=start;for(std::size_t i=0;i<6;++i){powered.vehicles[i].chassis.spinRadS.fill(powered.vehicles[i].chassis.vx/.32);
        for(auto& w:u[i].wheel)w={0,3500,1,30,true};}
    u[0].wheel[0].steerRad=.02;u[0].wheel[1].steerRad=.02;
    double maxResidual=0;unsigned hits=0;
    for(int i=0;i<2000;++i){const auto a=AdvanceCollisionFleetTick(powered.vehicles,p,u,radii,collision,.005);
        CHECK(a.valid&&a.tirePhysicalJ>=0&&a.tireNumericalJ>=0&&a.collisionLossJ>=0);
        maxResidual=std::max(maxResidual,std::abs(a.energyResidualJ));hits+=a.events;powered.vehicles=a.next;}
    CHECK(hits>0);
    std::printf("18000 vehicle ticks plus deterministic replay; %llu passive and %u powered impacts; max residual %.12g J\n",static_cast<unsigned long long>(events),hits,maxResidual);
}
