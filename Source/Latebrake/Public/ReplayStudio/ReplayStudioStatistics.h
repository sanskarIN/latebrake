#pragma once
#include "ReplayStudio/ReplayStudioTimeline.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

inline constexpr std::size_t SpeedBuckets = 12;
inline constexpr double SpeedBucketWidthKmh = 36.0;

struct StreamingMoments final {
    std::uint64_t count=0;
    double mean=0.0;
    double m2=0.0;
    double minimum=0.0;
    double maximum=0.0;
    bool Push(double value) noexcept {
        if(!Finite(value)) return false;
        if(count==std::numeric_limits<std::uint64_t>::max()) return false;
        if(count==0) {
            minimum=value;
            maximum=value;
        } else {
            minimum=std::min(minimum,value);
            maximum=std::max(maximum,value);
        }
        ++count;
        const double delta=value-mean;
        mean+=delta/static_cast<double>(count);
        m2+=delta*(value-mean);
        return Finite(mean)&&Finite(m2);
    }
    double Variance() const noexcept {
        return count>=2 ? std::max(0.0,m2/(static_cast<double>(count)-1.0)):0.0;
    }
    double StdDev() const noexcept {return std::sqrt(Variance());}
};

struct CarStatistics final {
    bool valid=false;
    std::uint64_t actor=0;
    std::uint64_t acceptedFrames=0;
    std::uint64_t contributingSegments=0;
    double observedSeconds=0.0;
    double distanceMeters=0.0;
    double brakingSeconds=0.0;
    double throttleSeconds=0.0;
    double coastingSeconds=0.0;
    double highSteeringSeconds=0.0;
    double strongDecelerationSeconds=0.0;
    double largestObservedAccelerationMps2=0.0;
    double largestObservedDecelerationMps2=0.0;
    double minimumRoadConfidence=1.0;
    double firstSeconds=0.0;
    double lastSeconds=0.0;
    StreamingMoments speedKmh{};
    StreamingMoments steeringMagnitude{};
    StreamingMoments throttle{};
    StreamingMoments brake{};
    std::array<std::uint64_t,SpeedBuckets> speedHistogram{};
    double AverageMovingSpeedKmh() const noexcept {
        return observedSeconds>0.0 ? (distanceMeters/observedSeconds)*3.6:0.0;
    }
    double BrakeShare() const noexcept {
        return observedSeconds>0.0 ? Clamp01(brakingSeconds/observedSeconds):0.0;
    }
    double ThrottleShare() const noexcept {
        return observedSeconds>0.0 ? Clamp01(throttleSeconds/observedSeconds):0.0;
    }
};

struct SessionStatistics final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::uint64_t acceptedFrames=0;
    double firstSeconds=0.0;
    double lastSeconds=0.0;
    double sampledSeconds=0.0;
    std::array<CarStatistics,CarCount> cars{};
    bool grantsAwards=false;
    bool changesRaceClock=false;
};

// Uses only chronological accepted samples. No interpolation, extrapolation,
// sector timing, official lap order or inferred road-contact claims.
inline SessionStatistics AnalyzeSession(const Timeline& timeline,
    TimeRange range={}, bool filterRange=false) noexcept {
    SessionStatistics out;
    if(timeline.Size()<2 || (filterRange&&!range.Valid())) return out;
    const Frame* previous=nullptr;
    for(std::size_t i=0;i<timeline.Size();++i) {
        const Frame* current=timeline.At(i);
        if(!current || ValidateFrame(*current)!=Reject::None) return {};
        if(filterRange && !range.Contains(current->activeSeconds)) {
            previous=nullptr;
            continue;
        }
        if(out.acceptedFrames==0) {
            out.attempt=current->attempt;
            out.revision=current->revision;
            out.firstSeconds=current->activeSeconds;
            for(std::size_t slot=0;slot<CarCount;++slot) {
                out.cars[slot].actor=current->cars[slot].actor;
                out.cars[slot].firstSeconds=current->activeSeconds;
            }
        }
        if(current->attempt!=out.attempt || current->revision!=out.revision)
            return {};
        out.lastSeconds=current->activeSeconds;
        ++out.acceptedFrames;
        for(std::size_t slot=0;slot<CarCount;++slot) {
            auto& stats=out.cars[slot];
            const auto& car=current->cars[slot];
            if(car.actor!=stats.actor) return {};
            ++stats.acceptedFrames;
            stats.lastSeconds=current->activeSeconds;
            stats.minimumRoadConfidence=std::min(stats.minimumRoadConfidence,
                car.roadConfidence);
            const double speed=SpeedKmh(Length(car.velocity));
            if(!stats.speedKmh.Push(speed) ||
               !stats.steeringMagnitude.Push(std::abs(car.steering)) ||
               !stats.throttle.Push(car.throttle) ||
               !stats.brake.Push(car.brake)) return {};
            const auto bucket=std::min(SpeedBuckets-1,
                static_cast<std::size_t>(speed/SpeedBucketWidthKmh));
            ++stats.speedHistogram[bucket];
        }
        if(previous) {
            const Reject transition=ValidateTransition(*previous,*current);
            if(transition!=Reject::None) return {};
            const double dt=current->activeSeconds-previous->activeSeconds;
            out.sampledSeconds+=dt;
            for(std::size_t slot=0;slot<CarCount;++slot) {
                const auto& a=previous->cars[slot];
                const auto& b=current->cars[slot];
                auto& stats=out.cars[slot];
                const double travelled=Distance(a.position,b.position);
                stats.distanceMeters+=travelled/100.0;
                stats.observedSeconds+=dt;
                ++stats.contributingSegments;
                if(b.brake>=0.25) stats.brakingSeconds+=dt;
                if(b.throttle>=0.25) stats.throttleSeconds+=dt;
                if(b.throttle<0.25 && b.brake<0.25) stats.coastingSeconds+=dt;
                if(std::abs(b.steering)>=0.70) stats.highSteeringSeconds+=dt;
                const double accel=(Length(b.velocity)-Length(a.velocity))/(100.0*dt);
                if(!Finite(accel)) return {};
                stats.largestObservedAccelerationMps2=std::max(
                    stats.largestObservedAccelerationMps2,accel);
                stats.largestObservedDecelerationMps2=std::max(
                    stats.largestObservedDecelerationMps2,-accel);
                if(accel<=-2.0) stats.strongDecelerationSeconds+=dt;
            }
        }
        previous=current;
    }
    if(out.acceptedFrames<2 || !Finite(out.sampledSeconds) ||
       out.sampledSeconds<=0.0) return {};
    for(auto& car:out.cars) {
        car.valid=car.contributingSegments>0 &&
            car.acceptedFrames==out.acceptedFrames &&
            Finite(car.distanceMeters) &&
            Finite(car.observedSeconds) && car.observedSeconds>0.0 &&
            Finite(car.largestObservedAccelerationMps2) &&
            Finite(car.largestObservedDecelerationMps2);
        if(!car.valid) return {};
    }
    out.valid=true;
    return out;
}

struct CompareMoments final {
    bool valid=false;
    double meanDelta=0.0;
    double minimumDelta=0.0;
    double maximumDelta=0.0;
    double dispersionDelta=0.0;
};

inline CompareMoments CompareStatistics(StreamingMoments a,
    StreamingMoments b) noexcept {
    if(a.count==0 || b.count==0) return {};
    const double mean=b.mean-a.mean;
    const double min=b.minimum-a.minimum;
    const double max=b.maximum-a.maximum;
    const double std=b.StdDev()-a.StdDev();
    if(!Finite(mean)||!Finite(min)||!Finite(max)||!Finite(std)) return {};
    return {true,mean,min,max,std};
}

struct CarStatisticsComparison final {
    bool valid=false;
    double averageSampledSpeedDeltaKmh=0.0;
    double observedDistanceDeltaMeters=0.0;
    double brakingShareDelta=0.0;
    double throttleShareDelta=0.0;
    CompareMoments speedDistribution{};
};

inline CarStatisticsComparison CompareCars(const CarStatistics& a,
    const CarStatistics& b) noexcept {
    if(!a.valid||!b.valid) return {};
    CarStatisticsComparison out;
    out.speedDistribution=CompareStatistics(a.speedKmh,b.speedKmh);
    if(!out.speedDistribution.valid) return out;
    out.averageSampledSpeedDeltaKmh=b.AverageMovingSpeedKmh()-a.AverageMovingSpeedKmh();
    out.observedDistanceDeltaMeters=b.distanceMeters-a.distanceMeters;
    out.brakingShareDelta=b.BrakeShare()-a.BrakeShare();
    out.throttleShareDelta=b.ThrottleShare()-a.ThrottleShare();
    out.valid=Finite(out.averageSampledSpeedDeltaKmh) &&
        Finite(out.observedDistanceDeltaMeters) &&
        Finite(out.brakingShareDelta)&&Finite(out.throttleShareDelta);
    return out;
}

} // namespace latebrake::studio
