#include "Physics/ContinuousDiskCollisionResearch.h"
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <limits>
using namespace LateBrake::PhysicsResearch;
#define CHECK(e) do{if(!(e)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#e);std::abort();}}while(false)
static bool Near(double a,double b,double t=1e-8){return std::abs(a-b)<=t*(1+std::abs(a)+std::abs(b));}
static std::uint64_t rng=89;
static double U(){rng=rng*6364136223846793005ULL+1;return static_cast<double>(rng>>11)*0x1p-53;}
int main(){
    std::array<DiskBody,2> b{{{0,0,100,0,1000,1},{4,0,-100,0,1000,1}}};
    DiskCollisionParameters p{1,128};
    auto r=AdvanceDiskDrift(b,p,.05);
    CHECK(r.valid&&r.events==1&&Near(r.last.seconds,.01));
    CHECK(Near(r.next[0].vxMps,-100)&&Near(r.next[1].vxMps,100)&&Near(r.dissipatedJ,0));
    p.restitution=0;r=AdvanceDiskDrift(b,p,.05);
    CHECK(r.valid&&r.events==1&&Near(r.next[0].vxMps,0)&&Near(r.dissipatedJ,1e7));
    b[1].yM=2;CHECK(AdvanceDiskDrift(b,p,.05).events==0);
    b[1].yM=0;b[1].xM=1;CHECK(!AdvanceDiskDrift(b,p,.05).valid);
    b[1].xM=2;b[1].vxMps=200;CHECK(AdvanceDiskDrift(b,p,.05).events==0);
    b[0].massKg=std::numeric_limits<double>::quiet_NaN();CHECK(!AdvanceDiskDrift(b,p,.05).valid);
    std::array<DiskBody,3> chain{{{0,0,100,0,1000,1},{3,0,0,0,1000,1},{6,0,0,0,1000,1}}};
    p={1,1};CHECK(!AdvanceDiskDrift(chain,p,.05).valid);
    p.maximumEvents=128;auto c=AdvanceDiskDrift(chain,p,.05);
    CHECK(c.valid&&c.events==2&&Near(c.next[2].vxMps,100));
    double worst=0;
    for(int i=0;i<30000;++i){
        const double radius=.2+U()*2,gap=.001+U()*.5,closing=20+U()*100;
        const double m1=100+U()*4000,m2=100+U()*4000,common=(U()-.5)*50,angle=U()*6.283185307;
        const double nx=std::cos(angle),ny=std::sin(angle),tangent=(U()-.5)*20;
        const std::array<DiskBody,2> initial{{{0,0,(common+closing)*nx-tangent*ny,(common+closing)*ny+tangent*nx,m1,radius},
            {(2*radius+gap)*nx,(2*radius+gap)*ny,common*nx-tangent*ny,common*ny+tangent*nx,m2,radius}}};
        p.restitution=U();const auto a=AdvanceDiskDrift(initial,p,.05);
        CHECK(a.valid&&a.events==1&&Near(a.last.seconds,gap/closing));
        CHECK(Near(m1*a.next[0].vxMps+m2*a.next[1].vxMps,m1*initial[0].vxMps+m2*initial[1].vxMps));
        CHECK(Near(m1*a.next[0].vyMps+m2*a.next[1].vyMps,m1*initial[0].vyMps+m2*initial[1].vyMps));
        CHECK(Near((a.next[1].vxMps-a.next[0].vxMps)*nx+(a.next[1].vyMps-a.next[0].vyMps)*ny,p.restitution*closing));
        CHECK(Near(a.dissipatedJ,.5*(1-p.restitution*p.restitution)*closing*closing/(1/m1+1/m2)));
        const auto h=AdvanceDiskDrift(initial,p,.025);CHECK(h.valid);
        const auto k=AdvanceDiskDrift(h.next,p,.025);CHECK(k.valid);
        CHECK(Near(a.next[0].xM,k.next[0].xM)&&Near(a.next[1].yM,k.next[1].yM));
        CHECK(Near(a.dissipatedJ,h.dissipatedJ+k.dissipatedJ));
        worst=std::max(worst,std::abs(a.energyResidualJ));
    }
    std::printf("30000 rotated impacts; conservation, restitution and partition checks; max energy residual %.12g J\n",worst);
}
