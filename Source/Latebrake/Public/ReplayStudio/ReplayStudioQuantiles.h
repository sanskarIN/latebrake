#pragma once
#include "ReplayStudio/ReplayStudioTimeline.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

namespace latebrake::studio {

inline constexpr std::size_t QuantileChannels=8;

enum class QuantileChannel : std::uint8_t {
    SpeedKmh, Throttle, Brake, AbsoluteSteering, RoadConfidence,
    AccelerationMps2, DecelerationMps2, OtherCarGapMeters
};

inline const char* QuantileLabel(QuantileChannel channel) noexcept {
    switch(channel) {
    case QuantileChannel::SpeedKmh:return "speed-kmh";
    case QuantileChannel::Throttle:return "throttle";
    case QuantileChannel::Brake:return "brake";
    case QuantileChannel::AbsoluteSteering:return "steering-absolute";
    case QuantileChannel::RoadConfidence:return "road-contact-confidence";
    case QuantileChannel::AccelerationMps2:return "acceleration-mps2";
    case QuantileChannel::DecelerationMps2:return "deceleration-mps2";
    case QuantileChannel::OtherCarGapMeters:return "nearest-other-meters";
    }
    return "invalid";
}

struct QuantileSet final {
    bool valid=false;
    QuantileChannel channel=QuantileChannel::SpeedKmh;
    int slot=-1;
    std::size_t samples=0;
    double minimum=0.0;
    double p05=0.0;
    double p10=0.0;
    double p25=0.0;
    double median=0.0;
    double p75=0.0;
    double p90=0.0;
    double p95=0.0;
    double maximum=0.0;
    double arithmeticMean=0.0;
    bool isOfficialLeaderboardMetric=false;
};

inline double QuantileInterpolated(std::span<const double> sorted,
    double probability) noexcept {
    if(sorted.empty()||!Finite(probability)||probability<0.0||
       probability>1.0)return std::numeric_limits<double>::quiet_NaN();
    if(sorted.size()==1)return sorted.front();
    const double scaled=probability*static_cast<double>(sorted.size()-1);
    const std::size_t lower=static_cast<std::size_t>(scaled);
    const std::size_t upper=std::min(sorted.size()-1,lower+1);
    const double blend=scaled-static_cast<double>(lower);
    return sorted[lower]+blend*(sorted[upper]-sorted[lower]);
}

inline QuantileSet SummarizeQuantiles(const Timeline& timeline,int slot,
    QuantileChannel channel,TimeRange range={},bool useRange=false) noexcept {
    QuantileSet out;
    if(!ValidSlot(slot)||timeline.Size()<2||
       static_cast<std::size_t>(channel)>=QuantileChannels||
       (useRange&&!range.Valid()))return out;
    std::array<double,MaximumSamples> values{};
    std::size_t count=0;
    double total=0.0;
    const Frame* previous=nullptr;
    for(std::size_t i=0;i<timeline.Size();++i) {
        const Frame* frame=timeline.At(i);
        if(!frame||ValidateFrame(*frame)!=Reject::None)return {};
        if(useRange&&!range.Contains(frame->activeSeconds)){
            previous=nullptr;continue;
        }
        const auto& car=frame->cars[static_cast<std::size_t>(slot)];
        const double speed=Length(car.velocity);
        double value=0.0;
        bool observed=true;
        switch(channel) {
        case QuantileChannel::SpeedKmh:value=SpeedKmh(speed);break;
        case QuantileChannel::Throttle:value=car.throttle;break;
        case QuantileChannel::Brake:value=car.brake;break;
        case QuantileChannel::AbsoluteSteering:value=std::abs(car.steering);break;
        case QuantileChannel::RoadConfidence:value=car.roadConfidence;break;
        case QuantileChannel::AccelerationMps2:
        case QuantileChannel::DecelerationMps2:
            if(!previous){observed=false;break;}
            if(ValidateTransition(*previous,*frame)!=Reject::None)return {};
            value=(speed-Length(previous->cars[static_cast<std::size_t>(slot)].velocity)) /
                (100.0*(frame->activeSeconds-previous->activeSeconds));
            if(channel==QuantileChannel::DecelerationMps2)value=-value;
            break;
        case QuantileChannel::OtherCarGapMeters:
            value=std::numeric_limits<double>::infinity();
            for(std::size_t other=0;other<CarCount;++other) {
                if(other==static_cast<std::size_t>(slot))continue;
                value=std::min(value,Distance(car.position,
                    frame->cars[other].position)/100.0);
            }
            break;
        }
        if(observed) {
            if(!Finite(value)||count>=MaximumSamples)return {};
            values[count++]=value;
            total+=value;
        }
        previous=frame;
    }
    if(count<2||!Finite(total))return out;
    std::sort(values.begin(),values.begin()+static_cast<std::ptrdiff_t>(count));
    const auto slice=std::span<const double>(values.data(),count);
    out.valid=true;
    out.channel=channel;
    out.slot=slot;
    out.samples=count;
    out.minimum=values[0];
    out.maximum=values[count-1];
    out.p05=QuantileInterpolated(slice,0.05);
    out.p10=QuantileInterpolated(slice,0.10);
    out.p25=QuantileInterpolated(slice,0.25);
    out.median=QuantileInterpolated(slice,0.50);
    out.p75=QuantileInterpolated(slice,0.75);
    out.p90=QuantileInterpolated(slice,0.90);
    out.p95=QuantileInterpolated(slice,0.95);
    out.arithmeticMean=total/static_cast<double>(count);
    out.valid=Finite(out.arithmeticMean)&&Finite(out.p05)&&Finite(out.p95);
    return out;
}

struct QuantileComparison final {
    bool valid=false;
    QuantileChannel channel=QuantileChannel::SpeedKmh;
    double minimumDelta=0.0;
    double medianDelta=0.0;
    double meanDelta=0.0;
    double p90Delta=0.0;
    double upperSpreadDelta=0.0;
    double lowerSpreadDelta=0.0;
    bool officialResultComparison=false;
};

inline QuantileComparison CompareQuantiles(const QuantileSet& baseline,
    const QuantileSet& candidate) noexcept {
    QuantileComparison out;
    if(!baseline.valid||!candidate.valid||
       baseline.channel!=candidate.channel||baseline.samples<2||
       candidate.samples<2)return out;
    out.channel=baseline.channel;
    out.minimumDelta=candidate.minimum-baseline.minimum;
    out.medianDelta=candidate.median-baseline.median;
    out.meanDelta=candidate.arithmeticMean-baseline.arithmeticMean;
    out.p90Delta=candidate.p90-baseline.p90;
    out.upperSpreadDelta=(candidate.p95-candidate.median)-
        (baseline.p95-baseline.median);
    out.lowerSpreadDelta=(candidate.median-candidate.p05)-
        (baseline.median-baseline.p05);
    out.valid=Finite(out.minimumDelta)&&Finite(out.medianDelta)&&
        Finite(out.meanDelta)&&Finite(out.p90Delta)&&
        Finite(out.upperSpreadDelta)&&Finite(out.lowerSpreadDelta);
    return out;
}

inline bool QuantilesOrdered(const QuantileSet& result) noexcept {
    return result.valid&&result.samples>=2&&
        result.minimum<=result.p05&&result.p05<=result.p10&&
        result.p10<=result.p25&&result.p25<=result.median&&
        result.median<=result.p75&&result.p75<=result.p90&&
        result.p90<=result.p95&&result.p95<=result.maximum&&
        result.arithmeticMean>=result.minimum-1e-7&&
        result.arithmeticMean<=result.maximum+1e-7;
}

} // namespace latebrake::studio
