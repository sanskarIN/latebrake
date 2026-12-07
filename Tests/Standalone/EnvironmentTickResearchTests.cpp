#include "Track/RubberEvolutionResearch.h"
#include "Physics/FixedTickBudgetResearch.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace LateBrake::TrackResearch;
using namespace LateBrake::PhysicsResearch;
#define REQUIRE(e) do { if (!(e)) { std::fprintf(stderr,"failed at %d: %s\n",__LINE__,#e); std::abort(); } } while(false)
static bool Near(double a,double b,double tol=1e-10) {
    return std::abs(a-b)<=tol*(1+std::abs(a)+std::abs(b));
}
static std::uint64_t rng=713;
static double Unit() {
    rng=rng*6364136223846793005ULL+1;
    return static_cast<double>(rng>>11)*0x1p-53;
}
int main() {
    const RubberParameters p{};
    RubberState start{0.2,0.5};
    const RubberForcing dry{1500,0,0},wet{1500,100,1};
    const auto d=AdvanceRubber(p,start,dry,5),w=AdvanceRubber(p,start,wet,5);
    REQUIRE(d.valid && w.valid && d.next.rubber>start.rubber && w.next.rubber<start.rubber);
    REQUIRE(d.next.dust<start.dust && d.gripMultiplier>w.gripMultiplier);
    auto noRates=p;
    noRates.depositionPerJoulePerM2=noRates.rainRemovalPerMm=noRates.agingPerSecond=0;
    noRates.dustDepositPerSecond=noRates.dustSweepPerJoulePerM2=noRates.dustWashPerMm=0;
    REQUIRE(AdvanceRubber(noRates,start,wet,5).next.rubber==start.rubber);
    REQUIRE(!AdvanceRubber(p,{-1,0},dry,1).valid);
    REQUIRE(!AdvanceRubber(p,start,{-1,0,0},1).valid);
    REQUIRE(!AdvanceRubber(p,start,dry,std::numeric_limits<double>::quiet_NaN()).valid);
    // Partition invariance and integrated flux balance over randomized cases.
    double maximumResidual=0;
    for(int i=0;i<20000;++i) {
        RubberState s{Unit(),Unit()};
        RubberForcing f{Unit()*1e6,Unit()*300,Unit()};
        const double dt=0.001+Unit()*9.9;
        const auto a=AdvanceRubber(p,s,f,dt),b=AdvanceRubber(p,s,f,dt/2);
        const auto c=AdvanceRubber(p,b.next,f,dt/2);
        REQUIRE(a.valid && b.valid && c.valid && ValidRubberState(a.next));
        REQUIRE(Near(a.next.rubber,c.next.rubber) && Near(a.next.dust,c.next.dust));
        REQUIRE(Near(a.rubberDeposited,b.rubberDeposited+c.rubberDeposited));
        REQUIRE(Near(a.dustRemoved,b.dustRemoved+c.dustRemoved));
        REQUIRE(a.gripMultiplier>=0.3 && a.gripMultiplier<=1.5);
        const double residual=a.next.rubber-s.rubber-a.rubberDeposited+a.rubberRemoved;
        maximumResidual=std::max(maximumResidual,std::abs(residual));
        REQUIRE(Near(residual,0));
        REQUIRE(Near(a.next.dust-s.dust,a.dustDeposited-a.dustRemoved));
    }
    // Large rate, tiny rate and full/empty boundaries.
    auto stiff=p; stiff.depositionPerJoulePerM2=0.01;
    REQUIRE(AdvanceRubber(stiff,{0,0},{1e6,0,0},10).next.rubber>0.999);
    auto tiny=noRates; tiny.agingPerSecond=1e-16;
    REQUIRE(Near(AdvanceRubber(tiny,{1,1},dry,1).rubberRemoved,1e-16,1e-17));
    RubberGrid<16> grid{};
    std::array<RubberForcing,16> forcing{};
    forcing[0]=dry; forcing[1]=wet;
    auto broken=forcing; broken[15].wetness=2;
    REQUIRE(!AdvanceRubberGrid(p,grid,broken,1).valid);
    REQUIRE(grid.cells[0].rubber==0);
    grid.active=2;
    REQUIRE(AdvanceRubberGrid(p,grid,broken,1).valid);
    grid.active=17;
    REQUIRE(!AdvanceRubberGrid(p,grid,forcing,1).valid);
    grid.active=16;
    for(int i=0;i<36000;++i) {
        if(i==18000) forcing[0]=wet;
        const auto a=AdvanceRubberGrid(p,grid,forcing,0.1);
        REQUIRE(a.valid); grid=a.next;
    }
    REQUIRE(grid.cells[0].rubber<0.3 && grid.cells[2].rubber==0);
    // Integer time accounting, partial execution, bounded overload and replay.
    FixedTickParameters t{};
    FixedTickState s{};
    auto plan=PlanFixedTicks(t,s,100'000'000);
    REQUIRE(plan.valid && plan.offeredTicks==16 && plan.backlogAfterOffer);
    auto c=CompleteFixedTicks(t,s,100'000'000,3);
    REQUIRE(c.valid && c.next.debtNs==85'000'000 && !c.interpolationReady);
    REQUIRE(!CompleteFixedTicks(t,s,100'000'000,17).valid);
    REQUIRE(!PlanFixedTicks(t,s,t.maximumDebtNs+1).valid);
    REQUIRE(!PlanFixedTicks(t,{0,std::numeric_limits<std::uint64_t>::max()},t.tickNs).valid);
    std::uint64_t elapsed=0;
    for(int i=0;i<100000;++i) {
        const auto dt=static_cast<std::uint64_t>(Unit()*40'000'000);
        const auto q=PlanFixedTicks(t,s,dt);
        REQUIRE(q.valid);
        const auto a=CompleteFixedTicks(t,s,dt,q.offeredTicks);
        REQUIRE(a.valid && a.interpolationReady && a.interpolationAlpha>=0 && a.interpolationAlpha<1);
        s=a.next; elapsed+=dt;
        REQUIRE(s.completedTicks*t.tickNs+s.debtNs==elapsed);
    }
    FixedTickState replay{};
    while(elapsed>0) {
        const auto dt=std::min<std::uint64_t>(elapsed,70'000'000);
        const auto q=PlanFixedTicks(t,replay,dt);
        REQUIRE(q.valid);
        const auto a=CompleteFixedTicks(t,replay,dt,q.offeredTicks);
        REQUIRE(a.valid); replay=a.next; elapsed-=dt;
    }
    REQUIRE(replay.completedTicks==s.completedTicks && replay.debtNs==s.debtNs);
    std::printf("20000 coverage scenarios; 576000 cell updates; 100000 tick frames; max rubber residual %.12g; ticks %llu\n",maximumResidual,static_cast<unsigned long long>(s.completedTicks));
}
