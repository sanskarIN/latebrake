#include "Physics/FourCornerForceYawResearch.h"
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <limits>
using namespace LateBrake::PhysicsResearch;
#define CHECK(e) do{if(!(e)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#e);std::abort();}}while(false)
static bool Near(double a,double b,double t=1e-8){return std::abs(a-b)<=t*(1+std::abs(a)+std::abs(b));}
static std::uint64_t rng=957;
static double U(){rng=rng*6364136223846793005ULL+1;return static_cast<double>(rng>>11)*0x1p-53;}
int main(){
    ForceYawInput in{};for(auto& w:in.wheel)w={3000,1,0,0,3000};
    in.desiredForwardN=4000;
    auto r=AllocateFourCornerForceYaw(in);
    CHECK(r.valid&&Near(r.forwardN,4000)&&Near(r.yawNm,0));
    for(double f:r.longitudinalN)CHECK(Near(f,1000));
    in.desiredYawNm=1600;
    r=AllocateFourCornerForceYaw(in);
    CHECK(r.valid&&Near(r.longitudinalN[0],500)&&Near(r.longitudinalN[1],1500));
    in.desiredYawNm=100000;
    r=AllocateFourCornerForceYaw(in);
    CHECK(r.valid&&Near(r.forwardN,4000)&&Near(r.yawNm,3200)&&Near(r.longitudinalN[0],0));
    // Front right saturated laterally, rear right retains propulsion capacity.
    in.wheel[1].lateralN=3000;in.desiredYawNm=0;
    r=AllocateFourCornerForceYaw(in);
    CHECK(r.valid&&r.longitudinalN[1]==0&&r.remainingCapacityN[1]==0);
    in.wheel[1].lateralN=3001;CHECK(!AllocateFourCornerForceYaw(in).valid);
    in.wheel[1].lateralN=0;in.wheel[1].minimumLongitudinalN=4000;CHECK(!AllocateFourCornerForceYaw(in).valid);
    in.wheel[1].minimumLongitudinalN=0;in.desiredForwardN=std::numeric_limits<double>::quiet_NaN();CHECK(!AllocateFourCornerForceYaw(in).valid);
    // Independent randomized feasibility and KKT checks. Construct limits
    // that include zero, then compare mirrored allocation and direct yaw.
    double worst=0;
    for(int n=0;n<30000;++n){
        ForceYawInput q{};q.frontAxleM=0.5+U()*2;q.rearAxleM=0.5+U()*2;q.halfTrackM=0.4+U();
        for(auto& w:q.wheel){w.normalN=100+U()*10000;w.friction=0.1+U()*2;
            const double cap=w.normalN*w.friction;w.lateralN=(U()*2-1)*cap;
            w.minimumLongitudinalN=-U()*cap;w.maximumLongitudinalN=U()*cap;}
        q.desiredForwardN=(U()*2-1)*40000;q.desiredYawNm=(U()*2-1)*40000;
        const auto a=AllocateFourCornerForceYaw(q);CHECK(a.valid);
        CHECK(Near(a.forwardN,std::clamp(q.desiredForwardN,a.minimumForwardN,a.maximumForwardN)));
        CHECK(Near(a.yawNm,std::clamp(q.desiredYawNm,a.minimumYawNm,a.maximumYawNm)));
        double f=0,yaw=0;
        for(std::size_t i=0;i<4;++i){const auto& w=q.wheel[i];const double x=a.longitudinalN[i];
            CHECK(x>=w.minimumLongitudinalN-1e-7&&x<=w.maximumLongitudinalN+1e-7);
            CHECK(std::hypot(x,w.lateralN)<=w.normalN*w.friction+1e-7);
            f+=x;yaw+=(i%2==0?-1:1)*q.halfTrackM*x+(i<2?q.frontAxleM:-q.rearAxleM)*w.lateralN;
        }
        CHECK(Near(f,a.forwardN)&&Near(yaw,a.yawNm));
        // Check the quadratic objective against independent feasible pair perturbations.
        for(std::size_t j=0;j<2;++j){const auto k=j+2;double x=a.longitudinalN[j],z=a.longitudinalN[k];
            double c=a.remainingCapacityN[j],d=a.remainingCapacityN[k];
            if(c<1e-6||d<1e-6)continue;
            const auto objective=[&](double v,double w){return v*v/(c*c)+w*w/(d*d);};
            for(double delta:{-10.0,-0.01,0.01,10.0}){
                double v=x+delta,w=z-delta;
                if(std::abs(v)<=c&&std::abs(w)<=d&&v>=q.wheel[j].minimumLongitudinalN&&v<=q.wheel[j].maximumLongitudinalN&&w>=q.wheel[k].minimumLongitudinalN&&w<=q.wheel[k].maximumLongitudinalN)
                    CHECK(objective(x,z)<=objective(v,w)+1e-10);
            }
        }
        auto mirror=q;std::swap(mirror.wheel[0],mirror.wheel[1]);std::swap(mirror.wheel[2],mirror.wheel[3]);
        for(auto& w:mirror.wheel)w.lateralN=-w.lateralN;
        mirror.desiredYawNm=-q.desiredYawNm;
        const auto m=AllocateFourCornerForceYaw(mirror);CHECK(m.valid&&Near(m.yawNm,-a.yawNm)&&Near(m.forwardN,a.forwardN));
        for(std::size_t i=0;i<4;++i)CHECK(Near(m.longitudinalN[i],a.longitudinalN[i^1]));
        worst=std::max(worst,std::abs(yaw-a.yawNm));
    }
    std::printf("30000 allocation scenarios; force circle, yaw priority and mirror checks; max yaw residual %.12g Nm\n",worst);
}
