#pragma once
#include "ReplayStudio/ReplayStudioTraffic.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::studio {

enum class EventType : std::uint8_t {
    BrakingOnset, AccelerationOnset, HeavySteering, CloseTraffic,
    SideBySide, RelativeClosing, ObservedTrafficSwap, LowRoadConfidence,
    VelocityDiscontinuity
};

inline const char* EventName(EventType type) noexcept {
    switch(type) {
    case EventType::BrakingOnset: return "braking-onset";
    case EventType::AccelerationOnset: return "acceleration-onset";
    case EventType::HeavySteering: return "heavy-steering";
    case EventType::CloseTraffic: return "close-traffic";
    case EventType::SideBySide: return "side-by-side";
    case EventType::RelativeClosing: return "relative-closing";
    case EventType::ObservedTrafficSwap: return "observed-swap";
    case EventType::LowRoadConfidence: return "low-road-confidence";
    case EventType::VelocityDiscontinuity: return "velocity-change";
    }
    return "unknown";
}

struct Event final {
    EventType type=EventType::BrakingOnset;
    std::uint64_t attempt=0;
    std::uint64_t sourceFrame=0;
    double seconds=0.0;
    int primary=-1;
    int other=-1;
    double measure=0.0;
    double confidence=0.0;
    bool valid=false;
    bool officialTimingVerdict=false;
    bool collisionVerdict=false;
};

inline bool ValidEvent(const Event& event) noexcept {
    return event.valid && event.attempt!=0 && event.sourceFrame!=0 &&
        ValidSlot(event.primary) &&
        (event.other==-1||(ValidSlot(event.other)&&event.other!=event.primary)) &&
        Finite(event.seconds) && event.seconds>0.0 && event.seconds<=MaximumSeconds &&
        Finite(event.measure) && Finite(event.confidence) &&
        event.confidence>=0.0 && event.confidence<=1.0 &&
        !event.officialTimingVerdict && !event.collisionVerdict;
}

struct EventThresholds final {
    double brakeOnset=0.35;
    double accelerationOnset=0.65;
    double heavySteering=0.75;
    double lowRoadConfidence=0.87;
    double closeTrafficCm=1000.0;
    double sideBySideCm=650.0;
    double minimumClosingCmps=150.0;
    double significantVelocityDeltaCmps=250.0;
    double cooldownSeconds=0.20;
};

inline bool ValidEventThresholds(const EventThresholds& s) noexcept {
    return Finite(s.brakeOnset) && s.brakeOnset>=0.1 && s.brakeOnset<=0.9 &&
        Finite(s.accelerationOnset) && s.accelerationOnset>=0.2 && s.accelerationOnset<=0.95 &&
        Finite(s.heavySteering) && s.heavySteering>=0.3 && s.heavySteering<=1.0 &&
        Finite(s.lowRoadConfidence) && s.lowRoadConfidence>=0.8 && s.lowRoadConfidence<=1.0 &&
        Finite(s.closeTrafficCm) && s.closeTrafficCm>=200.0 && s.closeTrafficCm<=3000.0 &&
        Finite(s.sideBySideCm) && s.sideBySideCm>=200.0 && s.sideBySideCm<=s.closeTrafficCm &&
        Finite(s.minimumClosingCmps) && s.minimumClosingCmps>=10.0 && s.minimumClosingCmps<=2000.0 &&
        Finite(s.significantVelocityDeltaCmps) && s.significantVelocityDeltaCmps>=30.0 &&
        s.significantVelocityDeltaCmps<=1500.0 &&
        Finite(s.cooldownSeconds) && s.cooldownSeconds>=0.0 && s.cooldownSeconds<=5.0;
}

inline constexpr std::size_t EventTypes=9;
inline std::size_t EventOrdinal(EventType event) noexcept {
    return static_cast<std::size_t>(event);
}

class EventJournal final {
public:
    EventJournal() noexcept { Reset(); }
    void Reset() noexcept {
        events_={};
        count_=0;
        oldest_=0;
        previous_={};
        havePrevious_=false;
        rejected_=0;
        lastTimes_.fill(-MaximumSeconds);
        pairStates_.fill(0);
    }
    std::size_t Size() const noexcept{return count_;}
    std::uint64_t Rejected() const noexcept{return rejected_;}
    const Event* At(std::size_t index) const noexcept {
        if(index>=count_) return nullptr;
        return &events_[(oldest_+index)%MaximumEvents];
    }
    bool ReadOnly() const noexcept {return true;}
    bool Observe(const Frame& frame,const EventThresholds& thresholds={}) noexcept {
        if(!ValidEventThresholds(thresholds) ||
           ValidateFrame(frame)!=Reject::None ||
           (havePrevious_&&ValidateTransition(previous_,frame)!=Reject::None)) {
            ++rejected_;
            return false;
        }
        if(havePrevious_) {
            for(std::size_t slot=0;slot<CarCount;++slot) {
                const auto& previous=previous_.cars[slot];
                const auto& current=frame.cars[slot];
                if(previous.brake<thresholds.brakeOnset &&
                   current.brake>=thresholds.brakeOnset)
                    Emit(frame,EventType::BrakingOnset,static_cast<int>(slot),-1,
                         current.brake,current.roadConfidence,thresholds);
                if(previous.throttle<thresholds.accelerationOnset &&
                   current.throttle>=thresholds.accelerationOnset)
                    Emit(frame,EventType::AccelerationOnset,static_cast<int>(slot),-1,
                         current.throttle,current.roadConfidence,thresholds);
                if(std::abs(previous.steering)<thresholds.heavySteering &&
                   std::abs(current.steering)>=thresholds.heavySteering)
                    Emit(frame,EventType::HeavySteering,static_cast<int>(slot),-1,
                         std::abs(current.steering),current.roadConfidence,thresholds);
                if(previous.roadConfidence>=thresholds.lowRoadConfidence &&
                   current.roadConfidence<thresholds.lowRoadConfidence)
                    Emit(frame,EventType::LowRoadConfidence,static_cast<int>(slot),-1,
                         current.roadConfidence,current.roadConfidence,thresholds);
                const double speedDelta=std::abs(
                    Length(current.velocity)-Length(previous.velocity));
                if(speedDelta>=thresholds.significantVelocityDeltaCmps)
                    Emit(frame,EventType::VelocityDiscontinuity,static_cast<int>(slot),-1,
                         speedDelta,current.roadConfidence,thresholds);
            }
        }
        Observation view;
        view.valid=true;
        view.attempt=frame.attempt;
        view.revision=frame.revision;
        view.lowerFrame=frame.sourceFrame;
        view.upperFrame=frame.sourceFrame;
        view.seconds=frame.activeSeconds;
        view.cars=frame.cars;
        std::size_t pairIndex=0;
        for(int i=0;i<static_cast<int>(CarCount);++i) {
            for(int j=i+1;j<static_cast<int>(CarCount);++j) {
                auto pair=ObservePair(view,i,j);
                if(!pair.valid) return false;
                std::uint8_t state=0;
                if(pair.gapCm<thresholds.closeTrafficCm) state|=1;
                if(pair.gapCm<thresholds.sideBySideCm &&
                   std::abs(pair.longitudinalGapCm)<500.0) state|=2;
                if(pair.closingCmps>thresholds.minimumClosingCmps) state|=4;
                if(havePrevious_) {
                    const std::uint8_t old=pairStates_[pairIndex];
                    if((state&1)&&!(old&1))
                        Emit(frame,EventType::CloseTraffic,i,j,pair.gapCm,
                            std::min(frame.cars[i].roadConfidence,
                                     frame.cars[j].roadConfidence),thresholds);
                    if((state&2)&&!(old&2))
                        Emit(frame,EventType::SideBySide,i,j,pair.gapCm,
                            std::min(frame.cars[i].roadConfidence,
                                     frame.cars[j].roadConfidence),thresholds);
                    if((state&4)&&!(old&4))
                        Emit(frame,EventType::RelativeClosing,i,j,pair.closingCmps,
                            std::min(frame.cars[i].roadConfidence,
                                     frame.cars[j].roadConfidence),thresholds);
                    // Measured relative longitudinal sign swap only. Never
                    // call this an official on-track overtake or race rank.
                    Observation previousView=view;
                    previousView.seconds=previous_.activeSeconds;
                    previousView.lowerFrame=previous_.sourceFrame;
                    previousView.upperFrame=previous_.sourceFrame;
                    previousView.cars=previous_.cars;
                    const auto oldPair=ObservePair(previousView,i,j);
                    if(oldPair.valid && oldPair.longitudinalGapCm*pair.longitudinalGapCm<0.0 &&
                       std::abs(oldPair.longitudinalGapCm)<=2000.0 &&
                       std::abs(pair.longitudinalGapCm)<=2000.0)
                        Emit(frame,EventType::ObservedTrafficSwap,i,j,
                             pair.longitudinalGapCm,
                             std::min(frame.cars[i].roadConfidence,
                                      frame.cars[j].roadConfidence),thresholds);
                }
                pairStates_[pairIndex++]=state;
            }
        }
        previous_=frame;
        havePrevious_=true;
        return true;
    }
    std::size_t CountType(EventType type) const noexcept {
        std::size_t n=0;
        for(std::size_t i=0;i<count_;++i)
            if(At(i)->type==type)++n;
        return n;
    }
    const Event* NextEvent(double seconds,int focus=-1) const noexcept {
        if(!Finite(seconds)||seconds<0.0||seconds>MaximumSeconds ||
           (focus!=-1&&!ValidSlot(focus)))return nullptr;
        for(std::size_t i=0;i<count_;++i) {
            const Event* e=At(i);
            if(e->seconds>seconds &&
               (focus==-1||e->primary==focus||e->other==focus))return e;
        }
        return nullptr;
    }
private:
    void Emit(const Frame& frame,EventType type,int first,int other,
              double measure,double confidence,
              const EventThresholds& thresholds) noexcept {
        const std::size_t ordinal=EventOrdinal(type);
        if(ordinal>=EventTypes||!ValidSlot(first)||!Finite(measure)||
           !Finite(confidence))return;
        const std::size_t group=(ordinal*CarCount+static_cast<std::size_t>(first));
        if(frame.activeSeconds-lastTimes_[group]<thresholds.cooldownSeconds)return;
        Event event{type,frame.attempt,frame.sourceFrame,frame.activeSeconds,
            first,other,measure,confidence,true,false,false};
        if(!ValidEvent(event)) return;
        if(count_<MaximumEvents) {
            events_[(oldest_+count_)%MaximumEvents]=event;
            ++count_;
        } else {
            events_[oldest_]=event;
            oldest_=(oldest_+1)%MaximumEvents;
        }
        lastTimes_[group]=frame.activeSeconds;
    }
    std::array<Event,MaximumEvents> events_{};
    std::array<double,EventTypes*CarCount> lastTimes_{};
    std::array<std::uint8_t,PairCount> pairStates_{};
    Frame previous_{};
    std::size_t count_=0;
    std::size_t oldest_=0;
    std::uint64_t rejected_=0;
    bool havePrevious_=false;
};

} // namespace latebrake::studio
