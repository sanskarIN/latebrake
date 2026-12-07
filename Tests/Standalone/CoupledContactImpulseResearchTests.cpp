#include "Physics/CoupledContactImpulseResearch.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace LateBrake::PhysicsResearch;
#define CHECK(e) do { if(!(e)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#e);std::abort();} }while(false)
static bool Near(double a,double b,double e=1e-8){return std::abs(a-b)<=e*(1+std::abs(a)+std::abs(b));}
static std::uint64_t rng=73;
static double U(){rng=rng*6364136223846793005ULL+1;return static_cast<double>(rng>>11)*0x1p-53;}
int main(){
    const CoupledContactParameters p{};
    const CoupledContactInput u{0.005,3500,1.2,0,0,0,true};
    const CoupledContactState s{20,4,90};
    auto a=AdvanceCoupledContact(p,s,u);
    CHECK(a.valid && a.meanForwardN>0 && a.meanLateralN<0);
    CHECK(a.next.angularRadS<s.angularRadS && a.next.forwardMps>s.forwardMps);
    CHECK(a.slipAfterMps<a.slipBeforeMps && a.endEnergyJ<a.startEnergyJ);
    CHECK(Near(a.startEnergyJ-a.endEnergyJ,a.physicalDissipationJ+a.numericalDissipationJ));
    CHECK(Near(p.inertiaKgM2*(a.next.angularRadS-s.angularRadS),-p.radiusM*a.forwardImpulseNs));
    auto mirrored=AdvanceCoupledContact(p,{-s.forwardMps,-s.lateralMps,-s.angularRadS},u);
    CHECK(mirrored.valid && Near(mirrored.meanForwardN,-a.meanForwardN) && Near(mirrored.meanLateralN,-a.meanLateralN));
    auto air=u;air.contact=false;air.normalN=0;air.shaftTorqueNm=50;
    auto airborne=AdvanceCoupledContact(p,s,air);
    CHECK(airborne.valid && airborne.meanForwardN==0 && airborne.physicalDissipationJ==0);
    CHECK(Near(airborne.next.angularRadS,s.angularRadS+air.seconds*50/p.inertiaKgM2));
    CHECK(Near(airborne.endEnergyJ-airborne.startEnergyJ,airborne.externalWorkJ));
    auto wet=u;wet.friction=0.4;
    auto b=AdvanceCoupledContact(p,s,wet);
    CHECK(b.valid && std::hypot(b.meanForwardN,b.meanLateralN)<std::hypot(a.meanForwardN,a.meanLateralN));
    auto invalid=u;invalid.seconds=std::numeric_limits<double>::quiet_NaN();
    CHECK(!AdvanceCoupledContact(p,s,invalid).valid);
    invalid=u;invalid.contact=false;
    CHECK(!AdvanceCoupledContact(p,s,invalid).valid);
    auto bad=p;bad.inertiaKgM2=0;
    CHECK(!AdvanceCoupledContact(bad,s,u).valid);
    const auto stationary=AdvanceCoupledContact(p,{},u);
    CHECK(stationary.valid && stationary.iterations==0 && stationary.endEnergyJ==0);
    // High contact stiffness must not alternate slip signs or inject energy.
    auto stiff=p;stiff.regularizationMps=0.001;stiff.inertiaKgM2=0.02;
    auto longStep=u;longStep.seconds=0.05;longStep.normalN=100000;longStep.friction=4;
    auto stiffResult=AdvanceCoupledContact(stiff,{10,0.1,34},longStep);
    CHECK(stiffResult.valid && stiffResult.slipAfterMps<stiffResult.slipBeforeMps);
    CHECK(stiffResult.next.angularRadS*stiff.radiusM>=stiffResult.next.forwardMps-1e-8);
    double maxResidual=0,maxImpulse=0;
    for(int i=0;i<30000;++i){
        CoupledContactParameters q{100+U()*1400,0.1+U()*8,0.2+U()*0.4,0.002+U()*2};
        CoupledContactState state{(U()-.5)*120,(U()-.5)*40,(U()-.5)*700};
        CoupledContactInput in{0.0001+U()*0.049,100+U()*12000,U()*3,(U()-.5)*8000,(U()-.5)*3000,(U()-.5)*500,true};
        auto r=AdvanceCoupledContact(q,state,in);
        CHECK(r.valid && r.physicalDissipationJ>=0 && r.numericalDissipationJ>=0);
        CHECK(r.slipAfterMps<=r.slipBeforeMps+1e-9);
        CHECK(std::hypot(r.meanForwardN,r.meanLateralN)<=in.normalN*in.friction+1e-7);
        CHECK(std::abs(r.energyResidualJ)<=1e-8*(1+r.startEnergyJ+r.endEnergyJ));
        CHECK(Near(q.massKg*(r.next.forwardMps-state.forwardMps),r.forwardImpulseNs+in.externalForwardN*in.seconds));
        CHECK(Near(q.inertiaKgM2*(r.next.angularRadS-state.angularRadS),-q.radiusM*r.forwardImpulseNs+in.shaftTorqueNm*in.seconds));
        maxResidual=std::max(maxResidual,std::abs(r.energyResidualJ));maxImpulse=std::max(maxImpulse,r.impulseResidualNs);
    }
    // Energy ledger and deterministic 300-second launch/cruise test.
    CoupledContactState state{};double total=0,loss=0;
    auto in=u;in.seconds=0.001;
    for(int i=0;i<300000;++i){
        in.shaftTorqueNm=i<10000?100:0;
        in.externalForwardN=-0.1*state.forwardMps*std::abs(state.forwardMps);
        const auto r=AdvanceCoupledContact(p,state,in),replay=AdvanceCoupledContact(p,state,in);
        CHECK(r.valid && r.next.forwardMps==replay.next.forwardMps);
        state=r.next;total+=r.externalWorkJ;loss+=r.physicalDissipationJ+r.numericalDissipationJ;
    }
    CHECK(Near(coupled_detail::Energy(p,state),total-loss,1e-6));
    // A smaller step should converge for a smooth, unsaturated trajectory.
    auto run=[&](int n){auto q=s;auto step=u;step.seconds=0.1/n;for(int i=0;i<n;++i){auto r=AdvanceCoupledContact(p,q,step);CHECK(r.valid);q=r.next;}return q;};
    auto reference=run(4000),coarse=run(20),fine=run(80);
    CHECK(std::abs(fine.angularRadS-reference.angularRadS)<std::abs(coarse.angularRadS-reference.angularRadS));
    std::printf("30000 random cases; 300000 long-run steps; max energy residual %.12g J; max impulse residual %.12g Ns\n",maxResidual,maxImpulse);
}
