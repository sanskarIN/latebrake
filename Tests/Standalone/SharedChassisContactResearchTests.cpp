#include "Physics/SharedChassisContactResearch.h"
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <limits>
using namespace LateBrake::PhysicsResearch;
#define CHECK(e) do{if(!(e)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#e);std::abort();}}while(false)
static bool Near(double a,double b,double t=1e-8){return std::abs(a-b)<=t*(1+std::abs(a)+std::abs(b));}
static std::uint64_t rng=531;
static double U(){rng=rng*6364136223846793005ULL+1;return static_cast<double>(rng>>11)*0x1p-53;}
int main(){
    SharedChassisParameters p{};SharedChassisInput in{};in.seconds=0.005;
    for(auto& w:in.wheel)w={0,3500,1,0,true};
    SharedChassisState s{};s.vx=20;s.spinRadS.fill(20/p.wheel[0].radiusM);
    auto r=AdvanceSharedChassis(p,s,in);CHECK(r.valid&&Near(r.endEnergyJ,r.startEnergyJ)&&Near(r.next.yawRadS,0));
    // One powered left wheel pushes forward and produces negative yaw.
    for(auto& w:in.wheel)w={};
    in.wheel[0]={0,3500,1,0,true};s.spinRadS[0]=90;
    r=AdvanceSharedChassis(p,s,in);CHECK(r.valid&&r.next.vx>s.vx&&r.next.yawRadS<0&&r.next.spinRadS[0]<s.spinRadS[0]);
    auto mirror=in;std::swap(mirror.wheel[0],mirror.wheel[1]);auto sm=s;std::swap(sm.spinRadS[0],sm.spinRadS[1]);
    auto m=AdvanceSharedChassis(p,sm,mirror);CHECK(m.valid&&Near(m.next.yawRadS,-r.next.yawRadS)&&Near(m.next.vx,r.next.vx));
    in.wheel[0].steerRad=0.4;r=AdvanceSharedChassis(p,s,in);CHECK(r.valid&&std::abs(r.next.vy)>0);
    auto bad=in;bad.wheel[0].contact=false;CHECK(!AdvanceSharedChassis(p,s,bad).valid);
    bad=in;bad.seconds=std::numeric_limits<double>::quiet_NaN();CHECK(!AdvanceSharedChassis(p,s,bad).valid);
    // Independent momentum balances, per-wheel friction limits and energy audit.
    double maxResidual=0;
    for(int n=0;n<15000;++n){
        SharedChassisState q{};q.vx=(U()-.5)*100;q.vy=(U()-.5)*30;q.yawRadS=(U()-.5)*4;
        for(auto& w:q.spinRadS)w=(U()-.5)*600;
        SharedChassisInput u{};u.seconds=0.0001+U()*0.02;u.externalXN=(U()-.5)*4000;u.externalYN=(U()-.5)*1000;u.externalYawNm=(U()-.5)*1000;
        for(auto& w:u.wheel)w={(U()-.5)*1.4,100+U()*7000,U()*2,(U()-.5)*500,true};
        const auto a=AdvanceSharedChassis(p,q,u);CHECK(a.valid);
        double x=u.externalXN*u.seconds,y=u.externalYN*u.seconds,z=u.externalYawNm*u.seconds;
        for(std::size_t i=0;i<4;++i){const auto& w=a.wheel[i];const auto& g=p.wheel[i];
            CHECK(std::hypot(w.longitudinalImpulseNs,w.lateralImpulseNs)<=u.seconds*u.wheel[i].normalN*u.wheel[i].friction+1e-7);
            CHECK(w.physicalDissipationJ>=0&&w.numericalDissipationJ>=0);
            CHECK(Near(g.inertiaKgM2*(a.next.spinRadS[i]-q.spinRadS[i]),u.wheel[i].shaftTorqueNm*u.seconds-g.radiusM*w.longitudinalImpulseNs));
            x+=w.bodyXImpulseNs;y+=w.bodyYImpulseNs;z+=w.yawImpulseNms;
        }
        CHECK(Near(p.massKg*(a.next.vx-q.vx),x)&&Near(p.massKg*(a.next.vy-q.vy),y));
        CHECK(Near(p.yawInertiaKgM2*(a.next.yawRadS-q.yawRadS),z));
        CHECK(std::abs(a.energyResidualJ)<=1e-8*(1+a.startEnergyJ+a.endEnergyJ));
        maxResidual=std::max(maxResidual,std::abs(a.energyResidualJ));
    }
    // Long passive drift decay, with four contacts and mixed steering angles.
    s={25,5,0.7,{90,70,100,50}};in.seconds=0.001;
    for(auto& w:in.wheel)w={0,3500,1,0,true};
    in.wheel[0].steerRad=in.wheel[1].steerRad=0.1;
    double initial=shared_contact_detail::Energy(p,s),loss=0;
    for(int i=0;i<30000;++i){auto a=AdvanceSharedChassis(p,s,in);CHECK(a.valid&&a.endEnergyJ<=a.startEnergyJ+1e-8);s=a.next;loss+=a.physicalDissipationJ+a.numericalDissipationJ;}
    CHECK(Near(initial-shared_contact_detail::Energy(p,s),loss,1e-6));
    // Operator splitting convergence against a refined reference, not a claim
    // that a single step solves the simultaneous four-wheel problem.
    auto run=[&](int n){SharedChassisState q{25,3,0.3,{90,70,100,50}};auto u=in;u.seconds=0.08/n;for(int i=0;i<n;++i){auto a=AdvanceSharedChassis(p,q,u);CHECK(a.valid);q=a.next;}return q;};
    const auto coarse=run(8),fine=run(64),reference=run(2048);
    const auto error=[&](const SharedChassisState& q){return std::hypot(q.vx-reference.vx,q.vy-reference.vy)+std::abs(q.yawRadS-reference.yawRadS);};
    CHECK(error(fine)<error(coarse));
    std::printf("15000 shared-chassis scenarios; 30000 passive steps; max energy residual %.12g J; convergence %.9g -> %.9g\n",maxResidual,error(coarse),error(fine));
}
