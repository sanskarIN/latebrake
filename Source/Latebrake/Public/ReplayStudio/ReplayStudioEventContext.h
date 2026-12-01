#pragma once
#include "ReplayStudio/ReplayStudioEvents.h"
#include "ReplayStudio/ReplayStudioStatistics.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

struct EventContextSettings final {
    double beforeSeconds=0.5;
    double afterSeconds=0.5;
    std::size_t minimumFramesEachSide=2;
    double maximumAssociationSeconds=0.015;
    bool Valid() const noexcept {
        return Finite(beforeSeconds)&&beforeSeconds>=0.05&&beforeSeconds<=3.0&&
            Finite(afterSeconds)&&afterSeconds>=0.05&&afterSeconds<=3.0&&
            minimumFramesEachSide>=1&&minimumFramesEachSide<=30&&
            Finite(maximumAssociationSeconds)&&maximumAssociationSeconds>=0.0&&
            maximumAssociationSeconds<=0.10;
    }
};

struct ContextHalf final {
    std::uint64_t samples=0;
    double firstSeconds=0.0;
    double lastSeconds=0.0;
    double meanSpeedKmh=0.0;
    double meanBrakeInput=0.0;
    double meanThrottleInput=0.0;
    double meanAbsSteering=0.0;
    double minimumConfidence=1.0;
    double observedDistanceMeters=0.0;
    double meanOtherGapMeters=0.0;
    std::uint64_t gapSamples=0;
    bool complete=false;
};

struct EventContext final {
    bool valid=false;
    EventType type=EventType::BrakingOnset;
    int primary=-1;
    int other=-1;
    std::uint64_t sourceFrame=0;
    std::uint64_t attempt=0;
    double eventSeconds=0.0;
    double evidenceSecondsBefore=0.0;
    double evidenceSecondsAfter=0.0;
    ContextHalf before{};
    ContextHalf after{};
    double meanSpeedChangeKmh=0.0;
    double brakeInputChange=0.0;
    double throttleInputChange=0.0;
    double nearestObservedOtherMeters=0.0;
    bool coverageSufficient=false;
    bool officialIncident=false;
    bool sourceAuthenticated=false;
};

inline EventContext InspectEventContext(const Timeline& timeline,
    const Event& event,EventContextSettings settings={}) noexcept {
    EventContext out;
    if(!settings.Valid()||!ValidEvent(event)||timeline.Size()<3||
       !timeline.First()||timeline.First()->attempt!=event.attempt)return out;
    const auto index=timeline.FindFrame(event.sourceFrame);
    if(!index)return out;
    const auto* anchor=timeline.At(*index);
    if(!anchor||std::abs(anchor->activeSeconds-event.seconds)>
       settings.maximumAssociationSeconds)return out;
    out.primary=event.primary;
    out.other=event.other;
    out.type=event.type;
    out.sourceFrame=event.sourceFrame;
    out.attempt=event.attempt;
    out.eventSeconds=event.seconds;
    out.nearestObservedOtherMeters=std::numeric_limits<double>::infinity();
    struct Collector final {
        StreamingMoments speed{};
        StreamingMoments brake{};
        StreamingMoments throttle{};
        StreamingMoments steering{};
        StreamingMoments otherGap{};
        ContextHalf half{};
        const Frame* previous=nullptr;
        bool Feed(const Frame& frame,int slot,int other) noexcept {
            const auto& car=frame.cars[static_cast<std::size_t>(slot)];
            if(half.samples==0)half.firstSeconds=frame.activeSeconds;
            half.lastSeconds=frame.activeSeconds;
            ++half.samples;
            half.minimumConfidence=std::min(half.minimumConfidence,
                car.roadConfidence);
            if(!speed.Push(SpeedKmh(Length(car.velocity)))||
               !brake.Push(car.brake)||!throttle.Push(car.throttle)||
               !steering.Push(std::abs(car.steering)))return false;
            if(ValidSlot(other)) {
                const auto& otherCar=frame.cars[static_cast<std::size_t>(other)];
                if(!otherGap.Push(Distance(car.position,otherCar.position)/100.0))
                    return false;
                ++half.gapSamples;
            }
            if(previous) {
                if(ValidateTransition(*previous,frame)!=Reject::None)return false;
                half.observedDistanceMeters+=
                    Distance(previous->cars[static_cast<std::size_t>(slot)].position,
                        car.position)/100.0;
            }
            previous=&frame;
            return true;
        }
        ContextHalf Finish(std::size_t minimum) const noexcept {
            ContextHalf out=half;
            out.meanSpeedKmh=speed.mean;
            out.meanBrakeInput=brake.mean;
            out.meanThrottleInput=throttle.mean;
            out.meanAbsSteering=steering.mean;
            out.meanOtherGapMeters=otherGap.mean;
            out.complete=out.samples>=minimum&&
                out.lastSeconds>out.firstSeconds&&
                Finite(out.observedDistanceMeters);
            return out;
        }
    };
    Collector previous,following;
    // Include the anchor exactly once (in the after window). This preserves
    // the sampled nature of the event's actual input transition.
    for(std::size_t i=0;i<timeline.Size();++i) {
        const Frame* frame=timeline.At(i);
        if(!frame||ValidateFrame(*frame)!=Reject::None)return {};
        const double delta=frame->activeSeconds-event.seconds;
        if(delta<0.0&&delta>=-settings.beforeSeconds) {
            if(!previous.Feed(*frame,event.primary,event.other))return {};
        } else if(delta>=0.0&&delta<=settings.afterSeconds) {
            if(!following.Feed(*frame,event.primary,event.other))return {};
        }
    }
    out.before=previous.Finish(settings.minimumFramesEachSide);
    out.after=following.Finish(settings.minimumFramesEachSide);
    out.evidenceSecondsBefore=out.before.samples?
        event.seconds-out.before.firstSeconds:0.0;
    out.evidenceSecondsAfter=out.after.samples?
        out.after.lastSeconds-event.seconds:0.0;
    out.meanSpeedChangeKmh=out.after.meanSpeedKmh-out.before.meanSpeedKmh;
    out.brakeInputChange=out.after.meanBrakeInput-out.before.meanBrakeInput;
    out.throttleInputChange=out.after.meanThrottleInput-out.before.meanThrottleInput;
    if(out.before.gapSamples)
        out.nearestObservedOtherMeters=std::min(out.nearestObservedOtherMeters,
            out.before.meanOtherGapMeters);
    if(out.after.gapSamples)
        out.nearestObservedOtherMeters=std::min(out.nearestObservedOtherMeters,
            out.after.meanOtherGapMeters);
    if(!Finite(out.nearestObservedOtherMeters))out.nearestObservedOtherMeters=0.0;
    out.coverageSufficient=out.before.complete&&out.after.complete;
    out.valid=out.coverageSufficient&&Finite(out.meanSpeedChangeKmh)&&
        Finite(out.brakeInputChange)&&Finite(out.throttleInputChange);
    return out;
}

inline constexpr std::size_t ContextListCapacity=128;
struct EventContextList final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::size_t sourceEvents=0;
    std::size_t inspected=0;
    std::size_t lackingCoverage=0;
    std::size_t retained=0;
    std::size_t overflow=0;
    std::array<EventContext,ContextListCapacity> contexts{};
    const EventContext* At(std::size_t index) const noexcept {
        return index<retained?&contexts[index]:nullptr;
    }
};

inline EventContextList CollectEventContexts(const Timeline& timeline,
    const EventJournal& events,EventContextSettings settings={},
    int onlySlot=-1) noexcept {
    EventContextList result;
    if(!settings.Valid()||timeline.Size()<3||
       (onlySlot!=-1&&!ValidSlot(onlySlot)))return result;
    result.attempt=timeline.First()->attempt;
    result.sourceEvents=events.Size();
    for(std::size_t i=0;i<events.Size();++i) {
        const Event* e=events.At(i);
        if(!e||!ValidEvent(*e))return {};
        if(onlySlot>=0&&e->primary!=onlySlot&&e->other!=onlySlot)continue;
        ++result.inspected;
        const auto context=InspectEventContext(timeline,*e,settings);
        if(!context.valid) {++result.lackingCoverage;continue;}
        if(result.retained<ContextListCapacity)
            result.contexts[result.retained++]=context;
        else ++result.overflow;
    }
    result.valid=true;
    return result;
}

struct EventContextChange final {
    bool valid=false;
    double speedDeltaKmh=0.0;
    double brakeDelta=0.0;
    double throttleDelta=0.0;
    double beforeDistanceMeters=0.0;
    double afterDistanceMeters=0.0;
    bool officialComparison=false;
};

inline EventContextChange CompareContext(const EventContext& a,
    const EventContext& b) noexcept {
    if(!a.valid||!b.valid||a.type!=b.type||a.primary!=b.primary)return {};
    EventContextChange out;
    out.speedDeltaKmh=b.meanSpeedChangeKmh-a.meanSpeedChangeKmh;
    out.brakeDelta=b.brakeInputChange-a.brakeInputChange;
    out.throttleDelta=b.throttleInputChange-a.throttleInputChange;
    out.beforeDistanceMeters=b.before.observedDistanceMeters-
        a.before.observedDistanceMeters;
    out.afterDistanceMeters=b.after.observedDistanceMeters-
        a.after.observedDistanceMeters;
    out.valid=Finite(out.speedDeltaKmh)&&Finite(out.brakeDelta)&&
        Finite(out.throttleDelta)&&Finite(out.beforeDistanceMeters)&&
        Finite(out.afterDistanceMeters);
    return out;
}

} // namespace latebrake::studio
