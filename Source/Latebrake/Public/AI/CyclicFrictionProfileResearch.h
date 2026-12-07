#pragma once
#include "AI/CyclicFrictionEnvelopeResearch.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace LateBrake::AIResearch {
// Continuous virtual pace profile between feasible cyclic envelope nodes.
// The path follows the prescribed segment geometry, not a steering command.
struct FrictionProfileSample {
    bool valid=false;
    double distanceM=0,squaredSpeed=0,speedMps=0;
    double longitudinalMps2=0,lateralMps2=0,ellipseUtilization=0;
    std::size_t segment=0;
};
namespace cyclic_profile_detail {
// Effective signed longitudinal ellipse scale required to reach the endpoint
// over the segment. The half-angle identity avoids subtracting two nearly
// equal asin values, including at lateral saturation.
inline double Effective(double q0,double q1,const FrictionSegment& s) noexcept {
    using cyclic_friction_detail::LateralCap;
    const double cap=LateralCap(s),difference=q1-q0;
    if(difference==0)return 0;
    if(!std::isfinite(cap))return difference/(2*s.lengthM);
    const auto cosAt=[&](double q) noexcept {
        const double ratio=std::clamp(q/cap,0.0,1.0);
        return std::sqrt((1-ratio)*(1+ratio));
    };
    const double x=difference/cap,y=cosAt(q0)+cosAt(q1);
    if(x==0)return difference/(s.lengthM*y);
    // cap*atan2(x,y) may underflow in the nearly straight limit; use
    // difference*(atan2(x,y)/x) to retain the physical scale.
    return (difference/s.lengthM)*(std::atan2(x,y)/x);
}
} // namespace cyclic_profile_detail
inline FrictionProfileSample SampleFrictionSegment(const FrictionSegment& s,
    double startSquared,double endSquared,double distanceM) noexcept {
    using namespace cyclic_friction_detail;
    if(!Valid(s)||!In(startSquared,0,40000)||!In(endSquared,0,40000)||!In(distanceM,0,s.lengthM))return {};
    const double cap=LateralCap(s);
    if(startSquared>cap||endSquared>cap)return {};
    const double effective=cyclic_profile_detail::Effective(startSquared,endSquared,s);
    const double limit=effective>=0?s.driveMps2:s.brakeMps2;
    if(!std::isfinite(effective)||std::abs(effective)>limit+1e-9*(1+limit))return {};
    const double lower=std::min(startSquared,endSquared),upper=std::max(startSquared,endSquared);
    FrictionSegment part=s;
    part.lengthM=effective>=0?distanceM:s.lengthM-distanceM;
    double q=std::clamp(Reach(lower,part,std::abs(effective)),lower,upper);
    if(distanceM==0)q=startSquared;
    if(distanceM==s.lengthM)q=endSquared;
    const double lateral=s.curvaturePerM*q,ratio=std::clamp(std::abs(lateral)/s.lateralMps2,0.0,1.0);
    const double longitudinal=effective*std::sqrt((1-ratio)*(1+ratio));
    const double longitudinalRatio=limit>0?longitudinal/limit:0;
    const double utilization=std::hypot(longitudinalRatio,ratio);
    if(utilization>1+1e-8)return {};
    return {true,distanceM,q,std::sqrt(q),longitudinal,lateral,utilization,0};
}
// Immutable construction from a validated route and its optimal envelope.
// Binary lookup supports negative and multi-lap distances with consistent
// wrap semantics. The start-of-segment convention applies at every boundary.
template<std::size_t N> class CyclicFrictionProfile {
public:
    static CyclicFrictionProfile Build(const CyclicFrictionRoute<N>& route) noexcept {
        CyclicFrictionProfile out{};
        const auto p=PlanCyclicFrictionEnvelope(route);
        if(!p.valid)return out;
        for(std::size_t i=0;i<p.count;++i){
            if(!SampleFrictionSegment(route.segment[i],p.squaredSpeed[i],p.squaredSpeed[(i+1)%p.count],route.segment[i].lengthM*.5).valid)return {};
            out.station_[i+1]=out.station_[i]+route.segment[i].lengthM;
        }
        out.route_=route;out.plan_=p;out.valid_=true;return out;
    }
    bool Valid() const noexcept{return valid_;}
    double LengthM() const noexcept{return valid_?station_[plan_.count]:0;}
    const CyclicFrictionPlan<N>& Plan() const noexcept{return plan_;}
    FrictionProfileSample Sample(double distanceM) const noexcept {
        if(!valid_||!cyclic_friction_detail::In(distanceM,-1e12,1e12))return {};
        double wrapped=std::fmod(distanceM,LengthM());
        if(wrapped<0)wrapped+=LengthM();
        if(wrapped>=LengthM())wrapped=0;
        std::size_t lo=0,hi=plan_.count;
        while(hi-lo>1){const auto mid=lo+(hi-lo)/2;
            if(station_[mid]<=wrapped)lo=mid;else hi=mid;}
        const auto& s=route_.segment[lo];
        const double local=std::clamp(wrapped-station_[lo],0.0,s.lengthM);
        auto result=SampleFrictionSegment(s,plan_.squaredSpeed[lo],plan_.squaredSpeed[(lo+1)%plan_.count],local);
        if(result.valid){result.distanceM=wrapped;result.segment=lo;}
        return result;
    }
private:
    bool valid_=false;
    CyclicFrictionRoute<N> route_{};
    CyclicFrictionPlan<N> plan_{};
    std::array<double,N+1> station_{};
};
} // namespace LateBrake::AIResearch
