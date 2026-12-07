#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace LateBrake::PhysicsResearch {
// Four virtual wheels in FL, FR, RL, RR order. Wheel force components are
// already expressed in the body frame. Common front/rear half-track only.
// Positive yaw is leftward; positive lateral force points left. Advisory
// allocation, not a native actuator command or a measured grip estimate.
struct CornerForceLimit {
    double normalN=0;
    double friction=0;
    double lateralN=0;
    double minimumLongitudinalN=0;
    double maximumLongitudinalN=0;
};
struct ForceYawInput {
    std::array<CornerForceLimit,4> wheel{};
    double frontAxleM=1.2;
    double rearAxleM=1.4;
    double halfTrackM=0.8;
    double desiredForwardN=0;
    double desiredYawNm=0;
};
struct ForceYawResult {
    bool valid=false;
    std::array<double,4> longitudinalN{};
    std::array<double,4> remainingCapacityN{};
    double forwardN=0;
    double yawNm=0;
    double lateralYawNm=0;
    double minimumForwardN=0;
    double maximumForwardN=0;
    double minimumYawNm=0;
    double maximumYawNm=0;
    double forwardResidualN=0;
    double yawResidualNm=0;
};
namespace force_yaw_detail {
inline bool In(double x,double lo,double hi) noexcept {
    return std::isfinite(x)&&x>=lo&&x<=hi;
}
struct Interval {double lo=0,hi=0,cap=0;};
inline bool Bound(const CornerForceLimit& w,Interval& b) noexcept {
    if(!In(w.normalN,0,100000)||!In(w.friction,0,4)||!In(w.lateralN,-400000,400000)||
       !In(w.minimumLongitudinalN,-400000,400000)||!In(w.maximumLongitudinalN,-400000,400000)||
       w.minimumLongitudinalN>w.maximumLongitudinalN)return false;
    const double peak=w.normalN*w.friction,lateral=std::abs(w.lateralN);
    if(lateral>peak)return false;
    // Factored circle avoids cancellation near full lateral saturation.
    b.cap=std::sqrt((peak-lateral)*(peak+lateral));
    b.lo=std::max(-b.cap,w.minimumLongitudinalN);
    b.hi=std::min(b.cap,w.maximumLongitudinalN);
    return b.lo<=b.hi;
}
// Minimize x^2/c1^2 + y^2/c2^2 at fixed x+y=total, with box constraints.
// If one wheel has zero remaining grip it is forced to zero by its interval.
inline std::array<double,2> Split(double total,const Interval& a,const Interval& b) noexcept {
    const double lower=std::max(a.lo,total-b.hi),upper=std::min(a.hi,total-b.lo);
    const double denominator=a.cap*a.cap+b.cap*b.cap;
    const double ideal=denominator>0?total*a.cap*a.cap/denominator:0;
    const double first=std::min(std::max(ideal,lower),upper);
    return {first,total-first};
}
} // namespace force_yaw_detail
// Lexicographic solution: first minimize total forward-force error, then yaw
// error at that force, then normalized longitudinal utilization. Each side
// has a feasible interval equal to the Minkowski sum of its two wheel boxes.
inline ForceYawResult AllocateFourCornerForceYaw(const ForceYawInput& u) noexcept {
    using namespace force_yaw_detail;
    if(!In(u.frontAxleM,0.1,5)||!In(u.rearAxleM,0.1,5)||!In(u.halfTrackM,0.1,3)||
       !In(u.desiredForwardN,-1600000,1600000)||!In(u.desiredYawNm,-10000000,10000000))return {};
    ForceYawResult out{};
    std::array<Interval,4> b{};
    for(std::size_t i=0;i<4;++i){
        if(!Bound(u.wheel[i],b[i]))return {};
        out.remainingCapacityN[i]=b[i].cap;
    }
    const double lmin=b[0].lo+b[2].lo,lmax=b[0].hi+b[2].hi;
    const double rmin=b[1].lo+b[3].lo,rmax=b[1].hi+b[3].hi;
    out.minimumForwardN=lmin+rmin;out.maximumForwardN=lmax+rmax;
    const double total=std::clamp(u.desiredForwardN,out.minimumForwardN,out.maximumForwardN);
    const double leftMin=std::max(lmin,total-rmax),leftMax=std::min(lmax,total-rmin);
    out.lateralYawNm=u.frontAxleM*(u.wheel[0].lateralN+u.wheel[1].lateralN)-
        u.rearAxleM*(u.wheel[2].lateralN+u.wheel[3].lateralN);
    // Yaw = lateral moment + halfTrack*(right-left).
    out.minimumYawNm=out.lateralYawNm+u.halfTrackM*(total-2*leftMax);
    out.maximumYawNm=out.lateralYawNm+u.halfTrackM*(total-2*leftMin);
    const double idealLeft=0.5*(total-(u.desiredYawNm-out.lateralYawNm)/u.halfTrackM);
    const double left=std::min(std::max(idealLeft,leftMin),leftMax),right=total-left;
    const auto l=Split(left,b[0],b[2]),r=Split(right,b[1],b[3]);
    out.longitudinalN={l[0],r[0],l[1],r[1]};
    out.forwardN=0;out.yawNm=out.lateralYawNm;
    for(std::size_t i=0;i<4;++i){
        const double f=out.longitudinalN[i],tol=1e-8*(1+b[i].cap);
        if(f<b[i].lo-tol||f>b[i].hi+tol)return {};
        out.forwardN+=f;
        out.yawNm+=(i%2==0?-1:1)*u.halfTrackM*f;
    }
    out.forwardResidualN=u.desiredForwardN-out.forwardN;
    out.yawResidualNm=u.desiredYawNm-out.yawNm;
    out.valid=true;
    return out;
}
} // namespace LateBrake::PhysicsResearch
