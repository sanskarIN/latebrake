#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>

namespace LateBrake::AIResearch {
// Virtual closed circuit, SI units. Segment i runs from node i to i+1.
// Constant segment curvature and acceleration limits; no grade, aero or
// control authority. Node caps can include a scenario's external pace limits.
struct FrictionSegment {
    double lengthM=10;
    double curvaturePerM=0;
    double lateralMps2=9;
    double driveMps2=4;
    double brakeMps2=8;
};
template<std::size_t N> struct CyclicFrictionRoute {
    static_assert(N>=2&&N<=512);
    std::size_t count=N;
    std::array<double,N> nodeSpeedCapMps{};
    std::array<FrictionSegment,N> segment{};
};
template<std::size_t N> struct CyclicFrictionPlan {
    bool valid=false;
    std::size_t count=0,settled=0;
    std::array<double,N> speedMps{},squaredSpeed{};
    std::array<double,N> initialSquaredCap{};
    std::array<std::size_t,N> limitingNode{};
    double maximumConstraintResidual=0;
};
namespace cyclic_friction_detail {
inline bool In(double x,double lo,double hi) noexcept {
    return std::isfinite(x)&&x>=lo&&x<=hi;
}
inline bool Valid(const FrictionSegment& s) noexcept {
    return In(s.lengthM,.001,10000)&&In(s.curvaturePerM,-2,2)&&
        In(s.lateralMps2,.1,50)&&In(s.driveMps2,0,50)&&In(s.brakeMps2,0,50);
}
inline double LateralCap(const FrictionSegment& s) noexcept {
    return s.curvaturePerM==0?std::numeric_limits<double>::infinity():
        s.lateralMps2/std::abs(s.curvaturePerM);
}
// Let q=v^2. Along a segment dq/ds=2a*sqrt(1-(q/Q)^2), Q=A_lat/|k|.
// Integrating gives asin(q/Q) increasing linearly with distance. The formula
// below avoids subtractive cancellation when Q is large (nearly straight).
inline double Reach(double q,const FrictionSegment& s,double longitudinal) noexcept {
    const double k=std::abs(s.curvaturePerM),delta=2*longitudinal*s.lengthM;
    if(k==0)return q+delta;
    // Overflow of the lateral cap occurs only in the straight-line limit.
    const double cap=s.lateralMps2/k;
    if(!std::isfinite(cap))return q+delta;
    q=std::min(q,cap);
    if(delta==0||q==cap)return q;
    const double ratio=q/cap,theta=delta/cap;
    if(theta>=std::acos(std::clamp(ratio,0.0,1.0)))return cap;
    const double spare=std::sqrt(std::max(0.0,(1-ratio)*(1+ratio)));
    const double result=q*std::cos(theta)+(delta*spare)*(theta==0?1:std::sin(theta)/theta);
    return std::clamp(result,q,cap);
}
} // namespace cyclic_friction_detail
// Greatest feasible vector of node squared speeds. Each directed edge has
// a nondecreasing reach map F(q)>=q on the feasible domain. Multi-source
// label setting: a settled minimum cannot be lowered by an unsettled node.
// Both directions across every segment are considered, including lap wrap.
// O(N^2), fixed storage, no convergence tolerance or arbitrary pass budget.
template<std::size_t N> CyclicFrictionPlan<N> PlanCyclicFrictionEnvelope(
    const CyclicFrictionRoute<N>& route) noexcept {
    using namespace cyclic_friction_detail;
    const auto count=route.count;
    if(count<2||count>N)return {};
    for(std::size_t i=0;i<count;++i)
        if(!Valid(route.segment[i])||!In(route.nodeSpeedCapMps[i],0,200))return {};
    CyclicFrictionPlan<N> out{};out.count=count;
    std::array<bool,N> settled{};
    for(std::size_t i=0;i<count;++i){
        const std::size_t prev=(i+count-1)%count;
        const double cap=route.nodeSpeedCapMps[i];
        out.squaredSpeed[i]=out.initialSquaredCap[i]=std::min({cap*cap,LateralCap(route.segment[i]),LateralCap(route.segment[prev])});
        out.limitingNode[i]=i;
    }
    for(std::size_t pass=0;pass<count;++pass){
        std::size_t best=count;
        for(std::size_t i=0;i<count;++i)
            if(!settled[i]&&(best==count||out.squaredSpeed[i]<out.squaredSpeed[best]))best=i;
        if(best==count)return {};
        settled[best]=true;++out.settled;
        const auto next=(best+1)%count,prev=(best+count-1)%count;
        const auto relax=[&](std::size_t to,const FrictionSegment& seg,double a) noexcept {
            if(settled[to])return;
            const double bound=Reach(out.squaredSpeed[best],seg,a);
            if(bound<out.squaredSpeed[to]){
                out.squaredSpeed[to]=bound;out.limitingNode[to]=out.limitingNode[best];
            }
        };
        relax(next,route.segment[best],route.segment[best].driveMps2);
        relax(prev,route.segment[prev],route.segment[prev].brakeMps2);
    }
    // Recheck both inequalities instead of trusting the label-setting loop.
    for(std::size_t i=0;i<count;++i){
        const auto j=(i+1)%count;const auto& s=route.segment[i];
        const double q=out.squaredSpeed[i],v=out.squaredSpeed[j];
        const double residual=std::max({0.0,v-Reach(q,s,s.driveMps2),q-Reach(v,s,s.brakeMps2),q-out.initialSquaredCap[i]});
        out.maximumConstraintResidual=std::max(out.maximumConstraintResidual,residual);
        if(residual>1e-10*(1+std::max(q,v)))return {};
        out.speedMps[i]=std::sqrt(q);
    }
    out.valid=true;return out;
}
} // namespace LateBrake::AIResearch
