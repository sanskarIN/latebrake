#include "Vehicles/RenderSnapshotInterpolationResearch.h"
#include <cstdio>
#include <cstdlib>
using namespace LateBrake::RenderResearch;
#define CHECK(e) do{if(!(e)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#e);std::abort();}}while(false)
static bool Near(double a,double b,double t=1e-10){return std::abs(a-b)<=t*(1+std::abs(a)+std::abs(b));}
static std::uint64_t rng=187;
static double U(){rng=rng*6364136223846793005ULL+1;return static_cast<double>(rng>>11)*0x1p-53;}
int main(){
    using render_snapshot_detail::Wrap;
    RenderSegment s{};s.previous.session=s.current.session=1;s.current.tick=1;s.tickNs=10'000'000;
    s.previous.positionM={0,0,0};s.current.positionM={1,0,0};
    s.previous.velocityMps=s.current.velocityMps={100,0,0};
    s.previous.yawRad=3.1;s.yawAdvanceRad=.1;s.current.yawRad=Wrap(3.2);
    s.wheelAdvanceRad={12,-12,0,6};
    for(std::size_t i=0;i<4;++i)s.current.wheelPhaseRad[i]=Wrap(s.wheelAdvanceRad[i]);
    auto r=InterpolateRenderSnapshot(s,.25);CHECK(r.valid&&Near(r.positionM[0],.25));
    CHECK(Near(r.wheelPhaseRad[0],3)&&Near(r.wheelPhaseRad[1],-3));
    CHECK(Near(r.yawRad,3.125));
    CHECK(InterpolateRenderSnapshot(s,0).positionM==s.previous.positionM);
    CHECK(InterpolateRenderSnapshot(s,1).wheelPhaseRad==s.current.wheelPhaseRad);
    auto bad=s;bad.current.tick=2;CHECK(!InterpolateRenderSnapshot(bad,.5).valid);
    bad=s;bad.current.session=2;CHECK(!InterpolateRenderSnapshot(bad,.5).valid);
    bad=s;bad.current.positionM[0]=50;CHECK(!InterpolateRenderSnapshot(bad,.5).valid);
    bad=s;bad.wheelAdvanceRad[0]=0;CHECK(!InterpolateRenderSnapshot(bad,.5).valid);
    CHECK(!InterpolateRenderSnapshot(s,-.1).valid&&!InterpolateRenderSnapshot(s,1.1).valid);
    bad=s;bad.previous.velocityMps[0]=std::numeric_limits<double>::quiet_NaN();CHECK(!InterpolateRenderSnapshot(bad,.5).valid);
    for(int i=0;i<20000;++i){
        RenderSegment q{};q.previous.session=q.current.session=1;q.previous.tick=10;q.current.tick=11;q.tickNs=10'000'000;
        for(std::size_t j=0;j<3;++j){q.previous.positionM[j]=U()*100;q.current.positionM[j]=q.previous.positionM[j]+(U()-.5)*2;
            q.previous.velocityMps[j]=(U()-.5)*1000;q.current.velocityMps[j]=(U()-.5)*1000;}
        q.previous.yawRad=(U()-.5)*6;q.yawAdvanceRad=(U()-.5)*.6;q.current.yawRad=Wrap(q.previous.yawRad+q.yawAdvanceRad);
        for(std::size_t j=0;j<4;++j){q.previous.wheelPhaseRad[j]=(U()-.5)*6;q.wheelAdvanceRad[j]=(U()-.5)*60;
            q.current.wheelPhaseRad[j]=Wrap(q.previous.wheelPhaseRad[j]+q.wheelAdvanceRad[j]);}
        auto prior=InterpolateRenderSnapshot(q,0);CHECK(prior.valid);
        for(int n=1;n<=10;++n){const double t=static_cast<double>(n)/10;const auto a=InterpolateRenderSnapshot(q,t);CHECK(a.valid);
            for(std::size_t j=0;j<3;++j){const double sign=q.current.positionM[j]>=q.previous.positionM[j]?1:-1;
                CHECK(sign*(a.positionM[j]-prior.positionM[j])>=-1e-12);
                CHECK(a.positionM[j]>=std::min(q.previous.positionM[j],q.current.positionM[j])-1e-12);
                CHECK(a.positionM[j]<=std::max(q.previous.positionM[j],q.current.positionM[j])+1e-12);}
            for(std::size_t j=0;j<4;++j)CHECK(std::abs(Wrap(a.wheelPhaseRad[j]-q.previous.wheelPhaseRad[j]-t*q.wheelAdvanceRad[j]))<1e-9);
            prior=a;}
    }
    std::printf("20000 randomized segments; 200000 interpolated frames; monotonic bounds and signed wheel phase validated\n");
}
