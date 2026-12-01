#pragma once
#include "ReplayStudio/ReplayStudioTelemetry.h"
#include "ReplayStudio/ReplayStudioFrameAudit.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

// Sampled-input analytics: explicitly observations, not steering advice or
// a vehicle dynamics estimator. No fabricated values at gaps or pauses.
inline constexpr std::size_t SignalMaximumPoints=MaximumSamples;
inline constexpr double SignalMinimumDt=1e-7;

enum class SignalChannel : std::uint8_t {
    SpeedKmh, LongitudinalAcceleration, LateralAcceleration,
    YawRateDegrees, SteeringRate, ThrottleRate, BrakeRate,
    BrakingInput, ThrottleInput, SteeringInput,
    ObservedLateralSlipRatio
};

struct SignalPoint final {
    bool valid=false;
    double seconds=0.0;
    std::uint64_t sourceFrame=0;
    double observed=0.0;
    double smoothed=0.0;
    bool sourceGapBefore=false;
    bool thresholdCrossed=false;
};

struct SignalSeries final {
    bool valid=false;
    int focus=-1;
    SignalChannel channel=SignalChannel::SpeedKmh;
    std::uint64_t attempt=0;
    std::size_t count=0;
    double minimum=0.0;
    double maximum=0.0;
    double mean=0.0;
    double maximumAbsolute=0.0;
    double coverageSeconds=0.0;
    std::uint64_t crossings=0;
    std::uint64_t sourceGaps=0;
    bool controlsPhysics=false;
    std::array<SignalPoint,SignalMaximumPoints> points{};
};

inline double ReplaySignalValue(const Frame& current,const Frame* previous,
    int focus,SignalChannel channel) noexcept {
    if(!ValidSlot(focus) || ValidateFrame(current)!=Reject::None)
        return std::numeric_limits<double>::quiet_NaN();
    const auto& c=current.cars[static_cast<std::size_t>(focus)];
    switch(channel) {
    case SignalChannel::SpeedKmh: return SpeedKmh(Length(c.velocity));
    case SignalChannel::BrakingInput:return c.brake;
    case SignalChannel::ThrottleInput:return c.throttle;
    case SignalChannel::SteeringInput:return c.steering;
    case SignalChannel::ObservedLateralSlipRatio: {
        const Point f{std::cos(c.headingRadians),std::sin(c.headingRadians),0.0};
        const Point r{-f.y,f.x,0.0};
        const double speed=Length(c.velocity);
        return speed<1.0?0.0:std::clamp(Dot(c.velocity,r)/speed,-1.0,1.0);
    }
    default:break;
    }
    if(!previous||ValidateTransition(*previous,current)!=Reject::None)
        return std::numeric_limits<double>::quiet_NaN();
    const double dt=current.activeSeconds-previous->activeSeconds;
    if(!Finite(dt)||dt<=SignalMinimumDt)
        return std::numeric_limits<double>::quiet_NaN();
    const auto& p=previous->cars[static_cast<std::size_t>(focus)];
    const Point acceleration=(c.velocity-p.velocity)/dt;
    const Point forward{std::cos(c.headingRadians),
                        std::sin(c.headingRadians),0.0};
    const Point right{-forward.y,forward.x,0.0};
    switch(channel) {
    case SignalChannel::LongitudinalAcceleration:return Dot(acceleration,forward)/100.0;
    case SignalChannel::LateralAcceleration:return Dot(acceleration,right)/100.0;
    case SignalChannel::YawRateDegrees:
        return WrapAngle(c.headingRadians-p.headingRadians)*180.0/(Pi*dt);
    case SignalChannel::SteeringRate:return (c.steering-p.steering)/dt;
    case SignalChannel::ThrottleRate:return (c.throttle-p.throttle)/dt;
    case SignalChannel::BrakeRate:return (c.brake-p.brake)/dt;
    default:return std::numeric_limits<double>::quiet_NaN();
    }
}

inline bool IsDerivedSignal(SignalChannel ch) noexcept {
    return ch==SignalChannel::LongitudinalAcceleration ||
        ch==SignalChannel::LateralAcceleration ||
        ch==SignalChannel::YawRateDegrees ||
        ch==SignalChannel::SteeringRate ||
        ch==SignalChannel::ThrottleRate ||
        ch==SignalChannel::BrakeRate;
}

inline SignalSeries BuildSignal(const Timeline& timeline,int focus,
    SignalChannel channel,TimeRange range={},bool restrictRange=false,
    unsigned smoothingRadius=2,double threshold=0.25) noexcept {
    SignalSeries result;
    if(!timeline.HasPlayback()||!ValidSlot(focus)||
       smoothingRadius>12||!Finite(threshold)||
       (restrictRange&&!range.Valid()))return result;
    if(!restrictRange)range=timeline.Range();
    const auto overlap=Intersect(range,timeline.Range());
    if(!overlap)return result;
    result.focus=focus;
    result.channel=channel;
    result.attempt=timeline.First()->attempt;
    const bool derivative=IsDerivedSignal(channel);
    for(std::size_t index=0;index<timeline.Size();++index) {
        const Frame* current=timeline.At(index);
        if(!current || !overlap->Contains(current->activeSeconds))continue;
        const Frame* previous=index?timeline.At(index-1):nullptr;
        const bool gap=previous && current->sourceFrame>previous->sourceFrame+1;
        if(gap)++result.sourceGaps;
        const double value=ReplaySignalValue(*current,previous,focus,channel);
        if(!Finite(value)) {
            if(derivative && index==0)continue;
            return {};
        }
        auto& sample=result.points[result.count++];
        sample.valid=true;
        sample.seconds=current->activeSeconds;
        sample.sourceFrame=current->sourceFrame;
        sample.observed=value;
        sample.sourceGapBefore=gap;
        if(result.count==1)result.minimum=result.maximum=value;
        else {
            result.minimum=std::min(result.minimum,value);
            result.maximum=std::max(result.maximum,value);
        }
        result.maximumAbsolute=std::max(result.maximumAbsolute,std::abs(value));
        result.mean+=value;
        if(result.count>1) {
            const auto& prior=result.points[result.count-2];
            if(!gap && prior.observed<threshold && value>=threshold) {
                sample.thresholdCrossed=true;
                ++result.crossings;
            }
            if(!gap)result.coverageSeconds+=sample.seconds-prior.seconds;
        }
    }
    if(result.count<2||result.coverageSeconds<=0.0)return {};
    result.mean/=static_cast<double>(result.count);
    // Moving triangular weights (not time interpolation), clipped at frame
    // boundaries and never allowed to cross a source-frame discontinuity.
    for(std::size_t i=0;i<result.count;++i) {
        double sum=0.0,weights=0.0;
        const std::size_t low=i>smoothingRadius?i-smoothingRadius:0;
        const std::size_t high=std::min(result.count-1,
            i+static_cast<std::size_t>(smoothingRadius));
        for(std::size_t j=low;j<=high;++j) {
            const auto first=std::min(i,j),last=std::max(i,j);
            bool contiguous=true;
            for(std::size_t k=first+1;k<=last;++k)
                if(result.points[k].sourceGapBefore) {contiguous=false;break;}
            if(!contiguous)continue;
            const double weight=static_cast<double>(smoothingRadius+1) -
                static_cast<double>(i>j?i-j:j-i);
            sum+=weight*result.points[j].observed;
            weights+=weight;
        }
        if(weights<=0.0)return {};
        result.points[i].smoothed=sum/weights;
        if(!Finite(result.points[i].smoothed))return {};
    }
    result.valid=true;
    return result;
}

struct SignalPairCorrelation final {
    bool valid=false;
    int focus=-1;
    SignalChannel first=SignalChannel::BrakingInput;
    SignalChannel second=SignalChannel::ThrottleInput;
    double pearson=0.0;
    double covariance=0.0;
    double firstMean=0.0;
    double secondMean=0.0;
    std::uint64_t samples=0;
    bool impliesCausation=false;
};

inline SignalPairCorrelation CompareSignals(const Timeline& timeline,
    int focus,SignalChannel first,SignalChannel second,
    TimeRange range={},bool restricted=false) noexcept {
    SignalPairCorrelation result;
    auto a=BuildSignal(timeline,focus,first,range,restricted,0);
    auto b=BuildSignal(timeline,focus,second,range,restricted,0);
    if(!a.valid||!b.valid)return result;
    result.focus=focus;result.first=first;result.second=second;
    std::size_t ia=0,ib=0;
    double sx=0,sy=0,sxx=0,syy=0,sxy=0;
    while(ia<a.count&&ib<b.count) {
        const auto& x=a.points[ia];
        const auto& y=b.points[ib];
        if(x.sourceFrame<y.sourceFrame){++ia;continue;}
        if(x.sourceFrame>y.sourceFrame){++ib;continue;}
        ++result.samples;
        sx+=x.observed;sy+=y.observed;
        sxx+=x.observed*x.observed;
        syy+=y.observed*y.observed;
        sxy+=x.observed*y.observed;
        ++ia;++ib;
    }
    if(result.samples<3)return {};
    const double n=static_cast<double>(result.samples);
    result.firstMean=sx/n;result.secondMean=sy/n;
    const double xx=std::max(0.0,sxx/n-result.firstMean*result.firstMean);
    const double yy=std::max(0.0,syy/n-result.secondMean*result.secondMean);
    result.covariance=sxy/n-result.firstMean*result.secondMean;
    const double scale=std::sqrt(xx*yy);
    result.pearson=scale>1e-12?
        std::clamp(result.covariance/scale,-1.0,1.0):0.0;
    result.valid=Finite(result.pearson)&&Finite(result.covariance);
    return result;
}

} // namespace latebrake::studio
