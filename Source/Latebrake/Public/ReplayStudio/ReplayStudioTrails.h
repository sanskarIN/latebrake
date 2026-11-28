#pragma once
#include "ReplayStudio/ReplayStudioGeometry.h"
#include "ReplayStudio/ReplayStudioTimeline.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::studio {

inline constexpr std::size_t MaximumTrailSegments=256;
inline constexpr std::size_t MaximumTrailMarkers=6;

struct TrailSegment final {
    bool valid=false;
    std::uint64_t firstFrame=0;
    std::uint64_t lastFrame=0;
    double firstSeconds=0.0;
    double lastSeconds=0.0;
    ScreenPoint begin{};
    ScreenPoint end{};
    double averageSpeedKmh=0.0;
    double averageBrake=0.0;
    bool connectedByEngineSamples=true;
    bool provesPhysicalContact=false;
};

struct ReplayTrail final {
    bool valid=false;
    int focusSlot=-1;
    std::uint64_t actor=0;
    std::size_t segmentCount=0;
    std::size_t skippedOffMapSegments=0;
    double firstSeconds=0.0;
    double lastSeconds=0.0;
    std::array<TrailSegment,MaximumTrailSegments> segments{};
    bool drawingChangesGame=false;
};

inline ReplayTrail BuildReplayTrail(const Timeline& timeline,int focus,
    Rect view,TimeRange range={},bool filterRange=false,
    std::size_t maxSegments=MaximumTrailSegments) noexcept {
    ReplayTrail result;
    if(!timeline.HasPlayback()||!ValidSlot(focus)||!view.Valid()||
       (filterRange&&!range.Valid())||maxSegments==0||
       maxSegments>MaximumTrailSegments)return result;
    result.focusSlot=focus;
    result.actor=timeline.First()->cars[static_cast<std::size_t>(focus)].actor;
    const Frame* previous=nullptr;
    std::size_t considered=0;
    for(std::size_t i=0;i<timeline.Size();++i) {
        const Frame* current=timeline.At(i);
        if(filterRange&&!range.Contains(current->activeSeconds)) {
            previous=nullptr;
            continue;
        }
        if(!previous) {
            previous=current;
            result.firstSeconds=current->activeSeconds;
            continue;
        }
        ++considered;
        if(ValidateTransition(*previous,*current)!=Reject::None)return {};
        result.lastSeconds=current->activeSeconds;
        previous=current;
    }
    if(considered==0)return result;
    // Deterministic budget: adjacent chronological source segments are
    // selected using a fixed stride, never by pretending unsampled points.
    const std::size_t stride=(considered+maxSegments-1)/maxSegments;
    previous=nullptr;
    std::size_t sourceSegment=0;
    for(std::size_t i=0;i<timeline.Size();++i) {
        const Frame* current=timeline.At(i);
        if(filterRange&&!range.Contains(current->activeSeconds)) {
            previous=nullptr;
            continue;
        }
        if(!previous){previous=current;continue;}
        if(sourceSegment++%stride!=0) {previous=current;continue;}
        const auto& before=previous->cars[static_cast<std::size_t>(focus)];
        const auto& after=current->cars[static_cast<std::size_t>(focus)];
        ScreenPoint a=ProjectScreen(before.position,view);
        ScreenPoint b=ProjectScreen(after.position,view);
        if(!a.valid||!b.valid) {
            ++result.skippedOffMapSegments;
            previous=current;
            continue;
        }
        double x1=a.x,y1=a.y,x2=b.x,y2=b.y;
        if(!ClipLineToRect(x1,y1,x2,y2,view)) {
            ++result.skippedOffMapSegments;
            previous=current;
            continue;
        }
        a.x=x1;a.y=y1;
        b.x=x2;b.y=y2;
        auto& segment=result.segments[result.segmentCount++];
        segment.valid=true;
        segment.firstFrame=previous->sourceFrame;
        segment.lastFrame=current->sourceFrame;
        segment.firstSeconds=previous->activeSeconds;
        segment.lastSeconds=current->activeSeconds;
        segment.begin=a;
        segment.end=b;
        segment.averageSpeedKmh=(SpeedKmh(Length(before.velocity))+
                                 SpeedKmh(Length(after.velocity)))/2.0;
        segment.averageBrake=(before.brake+after.brake)/2.0;
        previous=current;
    }
    result.valid=result.segmentCount>0;
    return result;
}

struct ReplayMapMarker final {
    bool valid=false;
    int slot=-1;
    std::uint64_t actor=0;
    ScreenPoint center{};
    ScreenPoint nose{};
    double speedKmh=0.0;
    double braking=0.0;
    bool selected=false;
    bool interactive=true;
};

struct ReplayMapMarkers final {
    bool valid=false;
    std::array<ReplayMapMarker,CarCount> cars{};
    std::size_t visible=0;
    int selectedSlot=-1;
    bool authoritativePosition=false;
};

inline ReplayMapMarkers BuildReplayMapMarkers(const Observation& sample,
    Rect map,int selectedSlot) noexcept {
    ReplayMapMarkers result;
    if(!ValidObservation(sample)||!map.Valid()||!ValidSlot(selectedSlot))
        return result;
    result.valid=true;
    result.selectedSlot=selectedSlot;
    for(std::size_t slot=0;slot<CarCount;++slot) {
        const auto& car=sample.cars[slot];
        const auto projected=ProjectScreen(car.position,map);
        if(!projected.valid)continue;
        const Point heading=car.position+Point{
            std::cos(car.headingRadians)*240.0,
            std::sin(car.headingRadians)*240.0,0.0};
        auto& marker=result.cars[slot];
        marker.valid=true;
        marker.slot=static_cast<int>(slot);
        marker.actor=car.actor;
        marker.center=projected;
        marker.nose=ProjectScreen(heading,map);
        marker.selected=slot==static_cast<std::size_t>(selectedSlot);
        marker.speedKmh=SpeedKmh(Length(car.velocity));
        marker.braking=car.brake;
        ++result.visible;
    }
    return result;
}

inline int HitReplayMarker(const ReplayMapMarkers& markers,
    double x,double y,double targetPixels=14.0) noexcept {
    if(!markers.valid||!Finite(x)||!Finite(y)||
       !Finite(targetPixels)||targetPixels<3.0||targetPixels>80.0)
        return -1;
    int best=-1;
    double bestSquared=targetPixels*targetPixels;
    // Select focus first on exact ties, otherwise nearest pixel center.
    for(int slot=static_cast<int>(CarCount)-1;slot>=0;--slot) {
        const auto& marker=markers.cars[static_cast<std::size_t>(slot)];
        if(!marker.valid||!marker.interactive)continue;
        const double dx=marker.center.x-x;
        const double dy=marker.center.y-y;
        const double squared=dx*dx+dy*dy;
        if(squared<bestSquared||
           (squared==bestSquared&&marker.selected)) {
            bestSquared=squared;
            best=slot;
        }
    }
    return best;
}

} // namespace latebrake::studio
