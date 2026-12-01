#pragma once
#include "ReplayStudio/ReplayStudioTimeline.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

namespace latebrake::studio {

// Author-provided approximate reference geometry; never substitutes for
// real Chaos pavement evidence, checkpoint overlap or a verified racing line.
inline constexpr std::array<Point,4> ReferenceCircuitCorners{{
    {2800.0,-1800.0,0.0},
    {2800.0,1800.0,0.0},
    {-2800.0,1800.0,0.0},
    {-2800.0,-1800.0,0.0}
}};
inline constexpr double ReferenceRoadHalfWidthCm=800.0;

struct CourseProjection final {
    bool valid=false;
    int segment=-1;
    double alongFraction=0.0;
    double alongMeters=0.0;
    double approximateProgressMeters=0.0;
    double crossTrackCm=0.0;
    double distanceToCenterlineCm=0.0;
    double distanceToNextCornerCm=0.0;
    Point nearest{};
    bool onReferenceRoad=false;
    bool checkpointPassed=false;
    bool authoritativeRoadContact=false;
};

inline double SegmentLength(std::size_t index) noexcept {
    if(index>=ReferenceCircuitCorners.size())return 0.0;
    return Distance(ReferenceCircuitCorners[index],
        ReferenceCircuitCorners[(index+1)%ReferenceCircuitCorners.size()]);
}

inline double ReferenceCircuitLengthMeters() noexcept {
    double total=0.0;
    for(std::size_t i=0;i<ReferenceCircuitCorners.size();++i)
        total+=SegmentLength(i)/100.0;
    return total;
}

inline CourseProjection ProjectReferenceCourse(Point position) noexcept {
    CourseProjection result;
    if(!Finite(position)||!Bounded(position,MaximumPositionCm))return result;
    double shortest=std::numeric_limits<double>::infinity();
    double accumulatedCm=0.0;
    for(std::size_t i=0;i<ReferenceCircuitCorners.size();++i) {
        const Point a=ReferenceCircuitCorners[i];
        const Point b=ReferenceCircuitCorners[(i+1)%ReferenceCircuitCorners.size()];
        const Point axis=b-a;
        const double squared=SquaredDistance(a,b);
        if(!Finite(squared)||squared<=0.0)return {};
        const double raw=Dot(position-a,axis)/squared;
        const double fraction=Clamp01(raw);
        const Point closest=a+axis*fraction;
        const double distance=Distance(position,closest);
        if(distance<shortest) {
            shortest=distance;
            const double direction=HorizontalCross(axis,position-a);
            result.valid=true;
            result.segment=static_cast<int>(i);
            result.alongFraction=fraction;
            result.alongMeters=fraction*std::sqrt(squared)/100.0;
            result.approximateProgressMeters=(accumulatedCm+
                fraction*std::sqrt(squared))/100.0;
            result.crossTrackCm=(direction>=0?1.0:-1.0)*distance;
            result.distanceToCenterlineCm=distance;
            result.distanceToNextCornerCm=(1.0-fraction)*std::sqrt(squared);
            result.nearest=closest;
            result.onReferenceRoad=distance<=ReferenceRoadHalfWidthCm &&
                std::abs(position.z)<200.0;
        }
        accumulatedCm+=std::sqrt(squared);
    }
    return result;
}

struct CornerObservation final {
    bool valid=false;
    int corner=-1;
    std::uint64_t sourceFrame=0;
    double activeSeconds=0.0;
    double speedKmh=0.0;
    double braking=0.0;
    double steeringMagnitude=0.0;
    double distanceToCornerCm=0.0;
    double crossTrackCm=0.0;
    bool onReferenceRoad=false;
    bool officialGateCrossing=false;
};

inline CornerObservation ObserveReferenceCorner(const Frame& frame,
    int slot,double maximumDistanceCm=1200.0) noexcept {
    CornerObservation result;
    if(ValidateFrame(frame)!=Reject::None||!ValidSlot(slot)||
       !Finite(maximumDistanceCm)||maximumDistanceCm<200.0||
       maximumDistanceCm>5000.0)return result;
    const auto& car=frame.cars[static_cast<std::size_t>(slot)];
    const auto projection=ProjectReferenceCourse(car.position);
    if(!projection.valid)return result;
    double distance=std::numeric_limits<double>::infinity();
    int nearest=-1;
    for(std::size_t i=0;i<ReferenceCircuitCorners.size();++i) {
        const double candidate=Distance(car.position,ReferenceCircuitCorners[i]);
        if(candidate<distance) {
            distance=candidate;
            nearest=static_cast<int>(i);
        }
    }
    if(!Finite(distance)||distance>maximumDistanceCm||nearest<0)return result;
    result.valid=true;
    result.corner=nearest;
    result.sourceFrame=frame.sourceFrame;
    result.activeSeconds=frame.activeSeconds;
    result.speedKmh=SpeedKmh(Length(car.velocity));
    result.braking=car.brake;
    result.steeringMagnitude=std::abs(car.steering);
    result.distanceToCornerCm=distance;
    result.crossTrackCm=projection.crossTrackCm;
    result.onReferenceRoad=projection.onReferenceRoad;
    return result;
}

struct CourseRegion final {
    std::uint64_t observations=0;
    double observedSeconds=0.0;
    double summedSpeedKmh=0.0;
    double peakSpeedKmh=0.0;
    double brakingSeconds=0.0;
    double highSteeringSeconds=0.0;
    double largestOffsetCm=0.0;
    bool officialCheckpointTimeKnown=false;
    double MeanSampledSpeedKmh() const noexcept {
        return observations>0?summedSpeedKmh/observations:0.0;
    }
};

struct CourseReview final {
    bool valid=false;
    int slot=-1;
    std::uint64_t attempt=0;
    std::uint64_t observedSamples=0;
    std::uint64_t outOfReferenceBounds=0;
    std::array<CourseRegion,4> segments{};
    double referenceCircuitLengthMeters=0.0;
    bool canEvaluateOfficialLaps=false;
};

inline CourseReview AnalyzeCourse(const Timeline& timeline,int slot,
    TimeRange range={},bool filterRange=false) noexcept {
    CourseReview result;
    if(!ValidSlot(slot)||timeline.Size()<2||
       (filterRange&&!range.Valid()))return result;
    result.slot=slot;
    result.attempt=timeline.First()->attempt;
    result.referenceCircuitLengthMeters=ReferenceCircuitLengthMeters();
    const Frame* previous=nullptr;
    for(std::size_t i=0;i<timeline.Size();++i) {
        const Frame* frame=timeline.At(i);
        if(!frame||ValidateFrame(*frame)!=Reject::None)return {};
        if(filterRange&&!range.Contains(frame->activeSeconds)) {
            previous=nullptr;
            continue;
        }
        const auto& car=frame->cars[static_cast<std::size_t>(slot)];
        const auto location=ProjectReferenceCourse(car.position);
        if(!location.valid)return {};
        if(!location.onReferenceRoad)++result.outOfReferenceBounds;
        const auto index=static_cast<std::size_t>(location.segment);
        auto& region=result.segments[index];
        ++region.observations;
        ++result.observedSamples;
        const double speed=SpeedKmh(Length(car.velocity));
        region.summedSpeedKmh+=speed;
        region.peakSpeedKmh=std::max(region.peakSpeedKmh,speed);
        region.largestOffsetCm=std::max(region.largestOffsetCm,
            location.distanceToCenterlineCm);
        if(previous) {
            if(ValidateTransition(*previous,*frame)!=Reject::None)return {};
            const double dt=frame->activeSeconds-previous->activeSeconds;
            region.observedSeconds+=dt;
            if(car.brake>=0.25)region.brakingSeconds+=dt;
            if(std::abs(car.steering)>=0.7)region.highSteeringSeconds+=dt;
        }
        previous=frame;
    }
    result.valid=result.observedSamples>=2;
    return result;
}

} // namespace latebrake::studio
