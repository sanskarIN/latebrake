#include "AI/CyclicFrictionEnvelopeResearch.h"
#include <cstdio>
#include <cstdlib>
#include <cstdint>
using namespace LateBrake::AIResearch;
#define CHECK(e) do{if(!(e)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#e);std::abort();}}while(false)
static bool Near(double a,double b,double t=1e-9){return std::abs(a-b)<=t*(1+std::abs(a)+std::abs(b));}
static std::uint64_t rng=27;
static double U(){rng=rng*6364136223846793005ULL+1;return static_cast<double>(rng>>11)*0x1p-53;}
// Independent long-double trigonometric implementation and repeated
// relaxation oracle, rather than duplicating the production label setting.
static long double ReachOracle(long double q,const FrictionSegment& s,long double a){
    const long double k=std::abs(static_cast<long double>(s.curvaturePerM));
    if(k==0)return q+2*a*s.lengthM;
    const long double cap=s.lateralMps2/k;
    const long double angle=std::asin(std::clamp(q/cap,0.0L,1.0L));
    return cap*std::sin(std::min(std::numbers::pi_v<long double>/2,angle+2*a*s.lengthM/cap));
}
template<std::size_t N> static std::array<long double,N> Oracle(const CyclicFrictionRoute<N>& r){
    std::array<long double,N> q{};
    const auto cap=[](const FrictionSegment& s){return s.curvaturePerM==0?std::numeric_limits<long double>::infinity():static_cast<long double>(s.lateralMps2)/std::abs(static_cast<long double>(s.curvaturePerM));};
    for(std::size_t i=0;i<r.count;++i)q[i]=std::min({static_cast<long double>(r.nodeSpeedCapMps[i])*r.nodeSpeedCapMps[i],cap(r.segment[i]),cap(r.segment[(i+r.count-1)%r.count])});
    for(std::size_t pass=0;pass<r.count;++pass){for(std::size_t i=0;i<r.count;++i){const auto j=(i+1)%r.count;const auto& s=r.segment[i];
        q[j]=std::min(q[j],ReachOracle(q[i],s,s.driveMps2));q[i]=std::min(q[i],ReachOracle(q[j],s,s.brakeMps2));}}
    return q;
}
int main(){
    CyclicFrictionRoute<8> route{};route.nodeSpeedCapMps.fill(100);route.nodeSpeedCapMps[0]=0;
    for(auto& s:route.segment)s={10,0,10,2,4};
    auto a=PlanCyclicFrictionEnvelope(route);CHECK(a.valid&&a.settled==8);
    CHECK(Near(a.squaredSpeed[1],40)&&Near(a.squaredSpeed[7],80)&&a.squaredSpeed[0]==0);
    CHECK(a.limitingNode[1]==0&&a.limitingNode[7]==0);
    route.nodeSpeedCapMps.fill(100);route.segment[2].curvaturePerM=.1;
    a=PlanCyclicFrictionEnvelope(route);CHECK(a.valid&&Near(a.squaredSpeed[2],100)&&Near(a.squaredSpeed[3],100));
    route.nodeSpeedCapMps[2]=0;a=PlanCyclicFrictionEnvelope(route);
    CHECK(a.valid&&Near(a.squaredSpeed[3],100*std::sin(.4)));
    auto invalid=route;invalid.count=9;CHECK(!PlanCyclicFrictionEnvelope(invalid).valid);
    invalid=route;invalid.segment[3].lengthM=0;CHECK(!PlanCyclicFrictionEnvelope(invalid).valid);
    invalid=route;invalid.nodeSpeedCapMps[1]=std::numeric_limits<double>::quiet_NaN();CHECK(!PlanCyclicFrictionEnvelope(invalid).valid);
    route.count=2;route.nodeSpeedCapMps[0]=20;route.nodeSpeedCapMps[1]=0;route.segment[0].driveMps2=0;route.segment[1].brakeMps2=0;
    a=PlanCyclicFrictionEnvelope(route);CHECK(a.valid&&a.squaredSpeed[1]==0);
    // Curvature near zero must reduce smoothly to the straight solution.
    FrictionSegment tiny{100,1e-200,10,2,4};CHECK(Near(cyclic_friction_detail::Reach(10,tiny,2),410));
    double worst=0;
    for(int n=0;n<4000;++n){
        CyclicFrictionRoute<64> q{};q.count=2+static_cast<std::size_t>(U()*63);
        for(std::size_t i=0;i<q.count;++i){q.nodeSpeedCapMps[i]=U()*120;
            q.segment[i]={.1+U()*150,(U()<.2?0:(U()-.5)*.3),.2+U()*20,U()*10,U()*15};}
        auto actual=PlanCyclicFrictionEnvelope(q);CHECK(actual.valid&&actual.settled==q.count);
        auto expected=Oracle(q);
        auto rotated=q;const std::size_t shift=static_cast<std::size_t>(U()*static_cast<double>(q.count));
        for(std::size_t i=0;i<q.count;++i){const auto j=(i+shift)%q.count;rotated.nodeSpeedCapMps[i]=q.nodeSpeedCapMps[j];rotated.segment[i]=q.segment[j];}
        auto rr=PlanCyclicFrictionEnvelope(rotated);CHECK(rr.valid);
        for(std::size_t i=0;i<q.count;++i){const auto j=(i+1)%q.count;const auto& s=q.segment[i];
            const double x=actual.squaredSpeed[i],y=actual.squaredSpeed[j];
            const double error=std::abs(x-static_cast<double>(expected[i]));worst=std::max(worst,error);
            CHECK(Near(x,static_cast<double>(expected[i])));
            CHECK(Near(rr.squaredSpeed[i],actual.squaredSpeed[(i+shift)%q.count]));
            CHECK(y<=static_cast<double>(ReachOracle(x,s,s.driveMps2))+1e-7);
            CHECK(x<=static_cast<double>(ReachOracle(y,s,s.brakeMps2))+1e-7);
            CHECK(x<=actual.initialSquaredCap[i]&&actual.limitingNode[i]<q.count);
        }
    }
    CyclicFrictionRoute<512> full{};full.nodeSpeedCapMps.fill(100);full.nodeSpeedCapMps[0]=0;
    auto f=PlanCyclicFrictionEnvelope(full);CHECK(f.valid&&f.settled==512);
    std::printf("4000 randomized cyclic routes; independent relaxation oracle and rotation invariance; max squared-speed difference %.12g\n",worst);
}
