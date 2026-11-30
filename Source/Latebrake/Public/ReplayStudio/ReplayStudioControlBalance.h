#pragma once
#include "ReplayStudio/ReplayStudioTimeline.h"
#include "ReplayStudio/ReplayStudioStatistics.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::studio {

enum class ControlMode : std::uint8_t {
    Coasting, Throttle, Braking, Simultaneous, SteeringLoad, Other
};
inline constexpr std::size_t ControlModes=6;

inline const char* ControlModeName(ControlMode mode) noexcept {
    switch(mode) {
    case ControlMode::Coasting:return "coasting";
    case ControlMode::Throttle:return "throttle";
    case ControlMode::Braking:return "braking";
    case ControlMode::Simultaneous:return "overlapping-input";
    case ControlMode::SteeringLoad:return "high-steering-load";
    case ControlMode::Other:return "other";
    }
    return "unknown";
}

struct ControlSettings final {
    double throttleThreshold=0.25;
    double brakeThreshold=0.25;
    double highSteeringThreshold=0.75;
    double minimumSpeedKmh=8.0;
    double minimumEpisodeSeconds=0.10;
    bool Valid() const noexcept {
        return Finite(throttleThreshold)&&throttleThreshold>=0.1&&
            throttleThreshold<=0.8&&Finite(brakeThreshold)&&
            brakeThreshold>=0.1&&brakeThreshold<=0.8&&
            Finite(highSteeringThreshold)&&highSteeringThreshold>=0.4&&
            highSteeringThreshold<=1.0&&Finite(minimumSpeedKmh)&&
            minimumSpeedKmh>=0.0&&minimumSpeedKmh<=120.0&&
            Finite(minimumEpisodeSeconds)&&minimumEpisodeSeconds>=0.05&&
            minimumEpisodeSeconds<=1.5;
    }
};

inline ControlMode ClassifyControl(const CarSample& car,
    ControlSettings settings={}) noexcept {
    if(!settings.Valid()||!ValidCar(car))return ControlMode::Other;
    const bool pedal=car.throttle>=settings.throttleThreshold;
    const bool brake=car.brake>=settings.brakeThreshold;
    if(pedal&&brake)return ControlMode::Simultaneous;
    if(brake)return ControlMode::Braking;
    if(pedal&&std::abs(car.steering)>=settings.highSteeringThreshold&&
       SpeedKmh(Length(car.velocity))>=settings.minimumSpeedKmh)
        return ControlMode::SteeringLoad;
    if(pedal)return ControlMode::Throttle;
    if(!pedal&&!brake)return ControlMode::Coasting;
    return ControlMode::Other;
}

inline constexpr std::size_t ControlEpisodesCapacity=160;
struct ControlEpisode final {
    bool valid=false;
    ControlMode mode=ControlMode::Other;
    int slot=-1;
    std::uint64_t attempt=0;
    std::uint64_t firstFrame=0;
    std::uint64_t lastFrame=0;
    std::uint64_t samples=0;
    double startSeconds=0.0;
    double endSeconds=0.0;
    double observedSeconds=0.0;
    double distanceMeters=0.0;
    double meanSpeedKmh=0.0;
    double meanThrottle=0.0;
    double meanBrake=0.0;
    double meanSteering=0.0;
    double minimumConfidence=1.0;
    bool throttleInputActuallyApplied=false;
    bool impliesWheelLock=false;
    bool officialDriverPenalty=false;
};

struct ControlBalanceReview final {
    bool valid=false;
    int slot=-1;
    std::uint64_t attempt=0;
    std::uint64_t totalSamples=0;
    double observedSeconds=0.0;
    std::array<double,ControlModes> secondsByMode{};
    std::array<std::uint64_t,ControlModes> samplesByMode{};
    std::size_t acceptedEpisodes=0;
    std::size_t skippedEpisodes=0;
    std::size_t droppedEpisodes=0;
    std::array<ControlEpisode,ControlEpisodesCapacity> episodes{};
    const ControlEpisode* At(std::size_t index) const noexcept {
        return index<acceptedEpisodes?&episodes[index]:nullptr;
    }
    double Share(ControlMode mode) const noexcept {
        const auto index=static_cast<std::size_t>(mode);
        return valid&&index<ControlModes&&observedSeconds>0.0?
            Clamp01(secondsByMode[index]/observedSeconds):0.0;
    }
};

inline ControlBalanceReview AnalyzeControlBalance(const Timeline& timeline,
    int slot,ControlSettings settings={},TimeRange range={},
    bool useRange=false) noexcept {
    ControlBalanceReview result;
    if(timeline.Size()<2||!ValidSlot(slot)||!settings.Valid()||
       (useRange&&!range.Valid()))return result;
    result.slot=slot;
    result.attempt=timeline.First()->attempt;
    ControlEpisode active{};
    StreamingMoments speed,throttle,brake,steering;
    bool activeValid=false;
    const auto flush=[&]() noexcept {
        if(!activeValid)return;
        activeValid=false;
        if(active.observedSeconds+TimeEpsilon<settings.minimumEpisodeSeconds||
           active.samples<2){++result.skippedEpisodes;return;}
        active.valid=true;
        active.meanSpeedKmh=speed.mean;
        active.meanThrottle=throttle.mean;
        active.meanBrake=brake.mean;
        active.meanSteering=steering.mean;
        active.throttleInputActuallyApplied=active.meanThrottle>=settings.throttleThreshold;
        if(result.acceptedEpisodes<ControlEpisodesCapacity)
            result.episodes[result.acceptedEpisodes++]=active;
        else {
            std::move(result.episodes.begin()+1,result.episodes.end(),
                result.episodes.begin());
            result.episodes.back()=active;
            ++result.droppedEpisodes;
        }
    };
    const Frame* previous=nullptr;
    for(std::size_t i=0;i<timeline.Size();++i) {
        const Frame* frame=timeline.At(i);
        if(!frame||ValidateFrame(*frame)!=Reject::None)return {};
        if(useRange&&!range.Contains(frame->activeSeconds)) {
            flush();previous=nullptr;continue;
        }
        if(previous&&ValidateTransition(*previous,*frame)!=Reject::None)return {};
        const auto& car=frame->cars[static_cast<std::size_t>(slot)];
        const ControlMode mode=ClassifyControl(car,settings);
        const std::size_t ordinal=static_cast<std::size_t>(mode);
        if(ordinal>=ControlModes)return {};
        ++result.totalSamples;
        ++result.samplesByMode[ordinal];
        if(!previous){previous=frame;continue;}
        const double dt=frame->activeSeconds-previous->activeSeconds;
        const double distance=Distance(car.position,
            previous->cars[static_cast<std::size_t>(slot)].position)/100.0;
        result.observedSeconds+=dt;
        result.secondsByMode[ordinal]+=dt;
        if(!activeValid||mode!=active.mode) {
            flush();
            active={};
            active.valid=false;
            active.mode=mode;
            active.slot=slot;
            active.attempt=frame->attempt;
            active.firstFrame=previous->sourceFrame;
            active.startSeconds=previous->activeSeconds;
            speed={};throttle={};brake={};steering={};
            activeValid=true;
        }
        active.endSeconds=frame->activeSeconds;
        active.lastFrame=frame->sourceFrame;
        active.observedSeconds+=dt;
        active.distanceMeters+=distance;
        active.minimumConfidence=std::min(active.minimumConfidence,
            std::min(car.roadConfidence,
                previous->cars[static_cast<std::size_t>(slot)].roadConfidence));
        ++active.samples;
        if(!speed.Push(SpeedKmh(Length(car.velocity)))||
           !throttle.Push(car.throttle)||!brake.Push(car.brake)||
           !steering.Push(car.steering))return {};
        previous=frame;
    }
    flush();
    double accounted=0.0;
    for(double duration:result.secondsByMode)accounted+=duration;
    result.valid=result.totalSamples>=2&&result.observedSeconds>0.0&&
        Finite(accounted)&&
        std::abs(accounted-result.observedSeconds)<1.0e-5;
    return result;
}

struct ControlBalanceDifference final {
    bool valid=false;
    int slot=-1;
    std::array<double,ControlModes> modeShareDelta{};
    double simultaneousSecondsDelta=0.0;
    double loadSecondsDelta=0.0;
    double brakingSecondsDelta=0.0;
    bool verifiesDriverSkill=false;
};

inline ControlBalanceDifference CompareControlBalance(
    const ControlBalanceReview& baseline,
    const ControlBalanceReview& candidate) noexcept {
    ControlBalanceDifference result;
    if(!baseline.valid||!candidate.valid||baseline.slot!=candidate.slot)return result;
    result.slot=baseline.slot;
    for(std::size_t i=0;i<ControlModes;++i) {
        const auto type=static_cast<ControlMode>(i);
        result.modeShareDelta[i]=candidate.Share(type)-baseline.Share(type);
    }
    result.simultaneousSecondsDelta=candidate.secondsByMode[
        static_cast<std::size_t>(ControlMode::Simultaneous)]-
        baseline.secondsByMode[static_cast<std::size_t>(ControlMode::Simultaneous)];
    result.loadSecondsDelta=candidate.secondsByMode[
        static_cast<std::size_t>(ControlMode::SteeringLoad)]-
        baseline.secondsByMode[static_cast<std::size_t>(ControlMode::SteeringLoad)];
    result.brakingSecondsDelta=candidate.secondsByMode[
        static_cast<std::size_t>(ControlMode::Braking)]-
        baseline.secondsByMode[static_cast<std::size_t>(ControlMode::Braking)];
    result.valid=Finite(result.simultaneousSecondsDelta)&&
        Finite(result.loadSecondsDelta)&&Finite(result.brakingSecondsDelta);
    return result;
}

} // namespace latebrake::studio
