#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <algorithm>

namespace LateBrake::PhysicsResearch {
// Circular proxy bodies for an offline game simulation. Frictionless central
// impacts only: no shape rotation, deformation, or persistent contact solver.
struct DiskBody {
    double xM=0,yM=0,vxMps=0,vyMps=0,massKg=1400,radiusM=1;
};
struct DiskCollisionParameters {
    double restitution=0.2;
    unsigned maximumEvents=128;
};
struct DiskImpact {
    std::size_t first=0,second=0;
    double seconds=0,impulseNs=0,dissipatedJ=0;
};
template<std::size_t N> struct DiskDriftResult {
    bool valid=false;
    std::array<DiskBody,N> next{};
    unsigned events=0;
    double dissipatedJ=0,energyResidualJ=0;
    DiskImpact last{};
};
namespace disk_detail {
inline bool In(double x,double lo,double hi) noexcept {
    return std::isfinite(x)&&x>=lo&&x<=hi;
}
inline bool Valid(const DiskBody& b) noexcept {
    return In(b.xM,-1e6,1e6)&&In(b.yM,-1e6,1e6)&&
        In(b.vxMps,-500,500)&&In(b.vyMps,-500,500)&&
        In(b.massKg,10,10000)&&In(b.radiusM,.1,10);
}
inline double Energy(const DiskBody& b) noexcept {
    return .5*b.massKg*(b.vxMps*b.vxMps+b.vyMps*b.vyMps);
}
struct Hit { bool valid=true,found=false; double time=0; };
inline Hit Find(const DiskBody& a,const DiskBody& b,double horizon) noexcept {
    const double x=b.xM-a.xM,y=b.yM-a.yM;
    const double vx=b.vxMps-a.vxMps,vy=b.vyMps-a.vyMps;
    const double r=a.radiusM+b.radiusM,d=std::hypot(x,y);
    const double tol=1e-8;
    if(d<r-tol)return {false,false,0};
    const double dot=x*vx+y*vy;
    if(dot>=-1e-10)return {};
    if(d<=r)return {true,true,0};
    const double vv=vx*vx+vy*vy,gap=(d-r)*(d+r);
    const double disc=dot*dot-vv*gap;
    if(disc<=0)return {};
    // Stable smaller root; avoids cancellation at a near-contact start.
    const double t=gap/(-dot+std::sqrt(disc));
    if(t>horizon)return {};
    return {true,true,t};
}
template<std::size_t N> void Drift(std::array<DiskBody,N>& bodies,double dt) noexcept {
    for(auto& b:bodies){b.xM+=dt*b.vxMps;b.yM+=dt*b.vyMps;}
}
inline bool Resolve(DiskBody& a,DiskBody& b,double restitution,DiskImpact& impact) noexcept {
    const double x=b.xM-a.xM,y=b.yM-a.yM,d=std::hypot(x,y);
    if(d<=0||std::abs(d-a.radiusM-b.radiusM)>1e-7)return false;
    const double nx=x/d,ny=y/d;
    const double v=(b.vxMps-a.vxMps)*nx+(b.vyMps-a.vyMps)*ny;
    if(v>=0)return false;
    const double mobility=1/a.massKg+1/b.massKg;
    const double j=-(1+restitution)*v/mobility;
    a.vxMps-=j*nx/a.massKg;a.vyMps-=j*ny/a.massKg;
    b.vxMps+=j*nx/b.massKg;b.vyMps+=j*ny/b.massKg;
    impact.impulseNs=j;impact.dissipatedJ=.5*(1-restitution*restitution)*v*v/mobility;
    return Valid(a)&&Valid(b);
}
} // namespace disk_detail
// Global earliest impact, then recompute all pair times. Simultaneous events
// are processed by stable index order, not a simultaneous complementarity
// solve. Initial deep overlap or exhausted event budget rejects transaction.
template<std::size_t N> DiskDriftResult<N> AdvanceDiskDrift(
    const std::array<DiskBody,N>& initial,const DiskCollisionParameters& p,double dt) noexcept {
    static_assert(N>0&&N<=64);
    using namespace disk_detail;
    if(!In(dt,0,.1)||!In(p.restitution,0,1)||p.maximumEvents==0||p.maximumEvents>4096)return {};
    DiskDriftResult<N> out{};out.next=initial;
    double start=0;
    for(const auto& b:initial){if(!Valid(b))return {};start+=Energy(b);}
    double remaining=dt;
    for(;;){
        bool found=false;double soon=remaining;std::size_t first=0,second=0;
        for(std::size_t i=0;i<N;++i)for(std::size_t j=i+1;j<N;++j){
            const auto h=Find(out.next[i],out.next[j],remaining);
            if(!h.valid)return {};
            if(h.found&&(!found||h.time<soon)){found=true;soon=h.time;first=i;second=j;}
        }
        if(!found){Drift(out.next,remaining);break;}
        if(out.events==p.maximumEvents)return {};
        Drift(out.next,soon);remaining=std::max(0.0,remaining-soon);
        DiskImpact impact{first,second,dt-remaining,0,0};
        if(!Resolve(out.next[first],out.next[second],p.restitution,impact))return {};
        out.last=impact;++out.events;out.dissipatedJ+=impact.dissipatedJ;
    }
    double end=0;
    for(const auto& b:out.next){if(!Valid(b))return {};end+=Energy(b);}
    for(std::size_t i=0;i<N;++i)for(std::size_t j=i+1;j<N;++j){
        if(std::hypot(out.next[i].xM-out.next[j].xM,out.next[i].yM-out.next[j].yM)<
           out.next[i].radiusM+out.next[j].radiusM-1e-8)return {};
    }
    out.energyResidualJ=end-start+out.dissipatedJ;
    if(std::abs(out.energyResidualJ)>1e-9*(1+start+end))return {};
    out.valid=true;return out;
}
} // namespace LateBrake::PhysicsResearch
