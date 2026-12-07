#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>

namespace LateBrake::RenderResearch {
// Committed game-simulation samples only. Render transforms must never be
// fed back to physics, timing, collision, or race classification.
struct RenderSnapshot {
    std::uint64_t session=0,tick=0;
    std::array<double,3> positionM{},velocityMps{};
    double yawRad=0;
    std::array<double,4> wheelPhaseRad{},steerRad{};
};
struct RenderSegment {
    RenderSnapshot previous{},current{};
    std::uint64_t tickNs=0;
    // Signed, unwrapped increments from previous to current, supplied by
    // the simulation integrator. Shortest-arc wheel rotation is incorrect.
    double yawAdvanceRad=0;
    std::array<double,4> wheelAdvanceRad{};
};
struct RenderInterpolation {
    bool valid=false;
    std::array<double,3> positionM{};
    double yawRad=0;
    std::array<double,4> wheelPhaseRad{},steerRad{};
};
namespace render_snapshot_detail {
inline constexpr double Pi=std::numbers::pi_v<double>;
inline bool In(double x,double lo,double hi) noexcept{return std::isfinite(x)&&x>=lo&&x<=hi;}
inline double Wrap(double x) noexcept{return std::remainder(x,2*Pi);}
inline bool Valid(const RenderSnapshot& s) noexcept {
    if(s.session==0||!In(s.yawRad,-Pi,Pi))return false;
    for(std::size_t i=0;i<3;++i)if(!In(s.positionM[i],-1e6,1e6)||!In(s.velocityMps[i],-500,500))return false;
    for(std::size_t i=0;i<4;++i)if(!In(s.wheelPhaseRad[i],-Pi,Pi)||!In(s.steerRad[i],-1.5,1.5))return false;
    return true;
}
inline bool ConsistentAngle(double a,double b,double advance) noexcept {
    return std::abs(Wrap(a+advance-b))<=1e-9;
}
// Monotone Hermite interpolation: discard opposing slopes, then limit
// normalized tangent magnitudes to the monotonicity-preserving radius 3.
// This prevents overshoot in each coordinate across a committed segment.
inline double Coordinate(double a,double b,double v0,double v1,double dt,double t) noexcept {
    const double d=b-a;if(d==0)return a;
    if(std::abs(d)<1e-12)return std::lerp(a,b,t);
    const double m0=v0*dt/d,m1=v1*dt/d;
    double p=std::max(0.0,m0),q=std::max(0.0,m1);
    const double length=std::hypot(p,q);
    if(length>3){p*=3/length;q*=3/length;}
    const double t2=t*t,t3=t2*t;
    const double u=std::clamp((3*t2-2*t3)+(t3-2*t2+t)*p+(t3-t2)*q,0.0,1.0);
    return std::lerp(a,b,u);
}
} // namespace render_snapshot_detail
// Refuse stale, nonconsecutive, teleported and internally inconsistent
// snapshots. No extrapolation. In overload, caller must hold a valid pose.
inline RenderInterpolation InterpolateRenderSnapshot(const RenderSegment& s,double alpha) noexcept {
    using namespace render_snapshot_detail;
    const auto& a=s.previous;const auto& b=s.current;
    if(!Valid(a)||!Valid(b)||a.session!=b.session||a.tick==std::numeric_limits<std::uint64_t>::max()||
        b.tick!=a.tick+1||s.tickNs<1000||s.tickNs>100'000'000||!In(alpha,0,1))return {};
    const double dt=static_cast<double>(s.tickNs)*1e-9;
    if(!In(s.yawAdvanceRad,-30*dt,30*dt)||!ConsistentAngle(a.yawRad,b.yawRad,s.yawAdvanceRad))return {};
    double distance=0;for(std::size_t i=0;i<3;++i)distance=std::hypot(distance,b.positionM[i]-a.positionM[i]);
    if(distance>500*dt)return {};
    for(std::size_t i=0;i<4;++i)if(!In(s.wheelAdvanceRad[i],-3000*dt,3000*dt)||
        !ConsistentAngle(a.wheelPhaseRad[i],b.wheelPhaseRad[i],s.wheelAdvanceRad[i]))return {};
    RenderInterpolation out{};
    if(alpha==0||alpha==1){const auto& endpoint=alpha==0?a:b;
        out.positionM=endpoint.positionM;out.yawRad=endpoint.yawRad;
        out.wheelPhaseRad=endpoint.wheelPhaseRad;out.steerRad=endpoint.steerRad;
    }else{
        for(std::size_t i=0;i<3;++i)out.positionM[i]=Coordinate(a.positionM[i],b.positionM[i],a.velocityMps[i],b.velocityMps[i],dt,alpha);
        out.yawRad=Wrap(a.yawRad+alpha*s.yawAdvanceRad);
        for(std::size_t i=0;i<4;++i){out.wheelPhaseRad[i]=Wrap(a.wheelPhaseRad[i]+alpha*s.wheelAdvanceRad[i]);
            out.steerRad[i]=std::lerp(a.steerRad[i],b.steerRad[i],alpha);}
    }
    out.valid=true;return out;
}
} // namespace LateBrake::RenderResearch
