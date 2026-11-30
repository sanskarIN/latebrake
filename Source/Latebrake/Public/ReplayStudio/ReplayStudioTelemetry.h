#pragma once
#include "ReplayStudio/ReplayStudioTimeline.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

enum class TelemetryChannel : std::uint8_t {
    SpeedKmh, Throttle, Brake, Steering, ContactConfidence,
    HeadingDegrees, VelocityX, VelocityY, VelocityZ
};

inline const char* TelemetryChannelName(TelemetryChannel channel) noexcept {
    switch(channel) {
    case TelemetryChannel::SpeedKmh:return "speed-kmh";
    case TelemetryChannel::Throttle:return "throttle";
    case TelemetryChannel::Brake:return "brake";
    case TelemetryChannel::Steering:return "steering";
    case TelemetryChannel::ContactConfidence:return "contact-confidence";
    case TelemetryChannel::HeadingDegrees:return "heading-degrees";
    case TelemetryChannel::VelocityX:return "velocity-x-cmps";
    case TelemetryChannel::VelocityY:return "velocity-y-cmps";
    case TelemetryChannel::VelocityZ:return "velocity-z-cmps";
    }
    return "unknown";
}

inline double TelemetryValue(const CarSample& car,
    TelemetryChannel channel) noexcept {
    switch(channel) {
    case TelemetryChannel::SpeedKmh:return SpeedKmh(Length(car.velocity));
    case TelemetryChannel::Throttle:return car.throttle;
    case TelemetryChannel::Brake:return car.brake;
    case TelemetryChannel::Steering:return car.steering;
    case TelemetryChannel::ContactConfidence:return car.roadConfidence;
    case TelemetryChannel::HeadingDegrees:return car.headingRadians*180.0/Pi;
    case TelemetryChannel::VelocityX:return car.velocity.x;
    case TelemetryChannel::VelocityY:return car.velocity.y;
    case TelemetryChannel::VelocityZ:return car.velocity.z;
    }
    return std::numeric_limits<double>::quiet_NaN();
}

inline constexpr std::size_t TelemetryMaximumPlotPoints=120;

struct TelemetryRawPoint final {
    bool valid=false;
    double seconds=0.0;
    double value=0.0;
    std::uint64_t sourceFrame=0;
};

struct TelemetryPlotPoint final {
    bool valid=false;
    double seconds=0.0;
    double value=0.0;
    std::uint64_t sourceFrame=0;
    bool extremaPreserved=false;
};

struct TelemetrySeries final {
    bool valid=false;
    int focusSlot=-1;
    TelemetryChannel channel=TelemetryChannel::SpeedKmh;
    double minimum=0.0;
    double maximum=0.0;
    double firstSeconds=0.0;
    double lastSeconds=0.0;
    std::size_t sourceSamples=0;
    std::size_t count=0;
    bool downsampled=false;
    bool authoritative=false;
    std::array<TelemetryPlotPoint,TelemetryMaximumPlotPoints> points{};
};

inline TelemetrySeries BuildTelemetrySeries(const Timeline& timeline,
    int focus,TelemetryChannel channel,TimeRange range={},
    bool filterRange=false,std::size_t maximumPoints=TelemetryMaximumPlotPoints) noexcept {
    TelemetrySeries result;
    if(!timeline.HasPlayback()||!ValidSlot(focus)||
       (filterRange&&!range.Valid())||maximumPoints<4||
       maximumPoints>TelemetryMaximumPlotPoints)return result;
    std::array<TelemetryRawPoint,MaximumSamples> raw{};
    std::size_t count=0;
    for(std::size_t i=0;i<timeline.Size();++i) {
        const Frame* frame=timeline.At(i);
        if(filterRange&&!range.Contains(frame->activeSeconds))continue;
        const auto& car=frame->cars[static_cast<std::size_t>(focus)];
        const double value=TelemetryValue(car,channel);
        if(!Finite(value))return {};
        raw[count++]={true,frame->activeSeconds,value,frame->sourceFrame};
    }
    if(count<2)return result;
    result.focusSlot=focus;
    result.channel=channel;
    result.sourceSamples=count;
    result.firstSeconds=raw[0].seconds;
    result.lastSeconds=raw[count-1].seconds;
    result.minimum=result.maximum=raw[0].value;
    for(std::size_t i=1;i<count;++i) {
        result.minimum=std::min(result.minimum,raw[i].value);
        result.maximum=std::max(result.maximum,raw[i].value);
    }
    // Fixed capacity, extrema-preserving bucket downsampling. The last
    // source sample is always kept and monotonic time ordering is retained.
    if(count<=maximumPoints) {
        for(std::size_t i=0;i<count;++i)
            result.points[result.count++]={true,raw[i].seconds,
                raw[i].value,raw[i].sourceFrame,false};
    } else {
        result.downsampled=true;
        const std::size_t buckets=(maximumPoints-2)/2;
        result.points[result.count++]={true,raw[0].seconds,
            raw[0].value,raw[0].sourceFrame,false};
        const std::size_t middle=count-2;
        for(std::size_t bucket=0;bucket<buckets;++bucket) {
            const std::size_t begin=1+(bucket*middle)/buckets;
            const std::size_t end=1+((bucket+1)*middle)/buckets;
            if(begin>=end)continue;
            std::size_t lowest=begin,highest=begin;
            for(std::size_t j=begin+1;j<end;++j) {
                if(raw[j].value<raw[lowest].value)lowest=j;
                if(raw[j].value>raw[highest].value)highest=j;
            }
            if(lowest==highest) {
                result.points[result.count++]={true,raw[lowest].seconds,
                    raw[lowest].value,raw[lowest].sourceFrame,true};
            } else {
                const std::size_t a=std::min(lowest,highest);
                const std::size_t b=std::max(lowest,highest);
                result.points[result.count++]={true,raw[a].seconds,
                    raw[a].value,raw[a].sourceFrame,true};
                result.points[result.count++]={true,raw[b].seconds,
                    raw[b].value,raw[b].sourceFrame,true};
            }
        }
        result.points[result.count++]={true,raw[count-1].seconds,
            raw[count-1].value,raw[count-1].sourceFrame,false};
    }
    if(result.count<2||result.count>maximumPoints)return {};
    for(std::size_t i=1;i<result.count;++i)
        if(result.points[i].seconds<=result.points[i-1].seconds)return {};
    result.valid=true;
    return result;
}

struct TelemetryAxis final {
    bool valid=false;
    double minimum=0.0;
    double maximum=0.0;
    double tickStep=0.0;
    unsigned ticks=0;
};

inline TelemetryAxis ChooseAxis(double minimum,double maximum,
    unsigned desiredTicks=5) noexcept {
    TelemetryAxis axis;
    if(!Finite(minimum)||!Finite(maximum)||maximum<minimum||
       desiredTicks<2||desiredTicks>16)return axis;
    const double span=std::max(1e-6,maximum-minimum);
    const double raw=span/static_cast<double>(desiredTicks-1);
    const double power=std::pow(10.0,std::floor(std::log10(raw)));
    if(!Finite(power)||power<=0.0)return axis;
    double nice=power;
    const double scaled=raw/power;
    if(scaled>5.0)nice=10.0*power;
    else if(scaled>2.0)nice=5.0*power;
    else if(scaled>1.0)nice=2.0*power;
    axis.minimum=std::floor(minimum/nice)*nice;
    axis.maximum=std::ceil(maximum/nice)*nice;
    if(axis.maximum<=axis.minimum)axis.maximum=axis.minimum+nice;
    axis.tickStep=nice;
    const double count=std::floor((axis.maximum-axis.minimum)/nice+0.5)+1.0;
    if(!Finite(count)||count<2||count>200)return {};
    axis.ticks=static_cast<unsigned>(count);
    axis.valid=true;
    return axis;
}

struct TelemetryOverlay final {
    bool valid=false;
    int firstSlot=-1;
    int secondSlot=-1;
    TelemetryChannel channel=TelemetryChannel::SpeedKmh;
    TelemetrySeries first{};
    TelemetrySeries second{};
    TelemetryAxis commonAxis{};
    bool officialGapInterpretation=false;
};

inline TelemetryOverlay BuildTelemetryOverlay(const Timeline& timeline,
    int first,int second,TelemetryChannel channel,
    TimeRange range={},bool filterRange=false) noexcept {
    TelemetryOverlay result;
    if(!ValidSlot(first)||!ValidSlot(second)||first==second)return result;
    result.first=BuildTelemetrySeries(timeline,first,channel,range,filterRange);
    result.second=BuildTelemetrySeries(timeline,second,channel,range,filterRange);
    if(!result.first.valid||!result.second.valid)return {};
    result.commonAxis=ChooseAxis(std::min(result.first.minimum,result.second.minimum),
        std::max(result.first.maximum,result.second.maximum));
    result.valid=result.commonAxis.valid;
    result.firstSlot=first;
    result.secondSlot=second;
    result.channel=channel;
    return result;
}

} // namespace latebrake::studio
