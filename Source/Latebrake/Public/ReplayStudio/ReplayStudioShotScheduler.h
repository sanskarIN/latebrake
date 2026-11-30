#pragma once
#include "ReplayStudio/ReplayStudioCamera.h"
#include "ReplayStudio/ReplayStudioHighlights.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::studio {

inline constexpr std::size_t MaximumShotDecisions=64;

struct ShotScheduleSettings final {
    double minimumShotSeconds=0.6;
    double maximumShotSeconds=6.0;
    double defaultShotSeconds=2.0;
    double eventLeadSeconds=0.15;
    bool autoInstallNativeCameras=false;
    bool allowOcclusionAssumptions=false;
};

inline bool ValidShotScheduleSettings(ShotScheduleSettings s) noexcept {
    return Finite(s.minimumShotSeconds)&&s.minimumShotSeconds>=0.2&&
        s.minimumShotSeconds<=5.0&&
        Finite(s.maximumShotSeconds)&&s.maximumShotSeconds>=s.minimumShotSeconds&&
        s.maximumShotSeconds<=30.0&&
        Finite(s.defaultShotSeconds)&&s.defaultShotSeconds>=s.minimumShotSeconds&&
        s.defaultShotSeconds<=s.maximumShotSeconds&&
        Finite(s.eventLeadSeconds)&&s.eventLeadSeconds>=0.0&&
        s.eventLeadSeconds<=1.0&&
        !s.autoInstallNativeCameras&&!s.allowOcclusionAssumptions;
}

inline CameraShot ShotForEvent(EventType kind) noexcept {
    switch(kind) {
    case EventType::ObservedTrafficSwap:return CameraShot::HighAerial;
    case EventType::SideBySide:return CameraShot::LeftSide;
    case EventType::CloseTraffic:return CameraShot::Chase;
    case EventType::RelativeClosing:return CameraShot::RightSide;
    case EventType::BrakingOnset:return CameraShot::Bonnet;
    case EventType::AccelerationOnset:return CameraShot::Rearward;
    case EventType::HeavySteering:return CameraShot::Orbit;
    case EventType::LowRoadConfidence:return CameraShot::HighAerial;
    case EventType::VelocityDiscontinuity:return CameraShot::TracksideSuggestion;
    }
    return CameraShot::Chase;
}

struct ShotDecision final {
    bool valid=false;
    TimeRange range{};
    int focusSlot=-1;
    CameraShot shot=CameraShot::Chase;
    std::uint64_t sourceEventFrame=0;
    unsigned sourcePriority=0;
    bool isSuggestion=true;
    bool collisionClearanceKnown=false;
    bool nativeCameraInstalled=false;
};

struct ShotSchedule final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::size_t count=0;
    std::array<ShotDecision,MaximumShotDecisions> shots{};
    bool automaticallyApplied=false;
};

inline bool ValidShotSchedule(const ShotSchedule& schedule,
    const Timeline& timeline) noexcept {
    if(!schedule.valid||!timeline.HasPlayback()||
       schedule.attempt!=timeline.First()->attempt||
       schedule.count==0||schedule.count>MaximumShotDecisions||
       schedule.automaticallyApplied)return false;
    for(std::size_t i=0;i<schedule.count;++i) {
        const auto& shot=schedule.shots[i];
        if(!shot.valid||!shot.range.Valid()||!ValidSlot(shot.focusSlot)||
           shot.range.start<timeline.First()->activeSeconds||
           shot.range.end>timeline.Last()->activeSeconds||
           shot.nativeCameraInstalled||shot.collisionClearanceKnown)return false;
        if(i&&shot.range.start<schedule.shots[i-1].range.end)return false;
    }
    return true;
}

inline ShotSchedule ProposeShotSchedule(const Timeline& timeline,
    const HighlightList& highlights,
    ShotScheduleSettings settings={}) noexcept {
    ShotSchedule result;
    if(!timeline.HasPlayback()||!highlights.valid||
       highlights.attempt!=timeline.First()->attempt||
       !ValidShotScheduleSettings(settings))return result;
    result.attempt=timeline.First()->attempt;
    const double beginning=timeline.First()->activeSeconds;
    const double ending=timeline.Last()->activeSeconds;
    if(ending-beginning<settings.minimumShotSeconds)return result;
    double cursor=beginning;
    for(std::size_t i=0;i<highlights.count&&result.count<MaximumShotDecisions;++i) {
        const auto& event=highlights.items[i];
        if(!ValidHighlight(event,timeline))continue;
        double start=std::max(cursor,event.representativeSeconds-
            settings.eventLeadSeconds);
        if(start>cursor+settings.minimumShotSeconds &&
           result.count<MaximumShotDecisions-1) {
            const double end=std::min(start,cursor+settings.defaultShotSeconds);
            if(end-cursor>=settings.minimumShotSeconds)
                result.shots[result.count++]={true,{cursor,end},0,
                    CameraShot::Chase,0,0,true,false,false};
            cursor=start;
        }
        const double shotEnd=std::min(ending,
            std::min(start+settings.maximumShotSeconds,
                std::max(start+settings.minimumShotSeconds,event.range.end)));
        if(shotEnd-start<settings.minimumShotSeconds)continue;
        result.shots[result.count++]={true,{start,shotEnd},event.focusSlot,
            ShotForEvent(event.sourceEvent),event.sourceFrame,
            event.priority,true,false,false};
        cursor=shotEnd;
    }
    if(cursor<ending && result.count<MaximumShotDecisions) {
        const double end=std::min(ending,cursor+settings.defaultShotSeconds);
        if(end-cursor>=settings.minimumShotSeconds)
            result.shots[result.count++]={true,{cursor,end},0,
                CameraShot::Chase,0,0,true,false,false};
    }
    if(result.count==0) {
        const double end=std::min(ending,beginning+settings.defaultShotSeconds);
        result.shots[result.count++]={true,{beginning,end},0,
            CameraShot::Chase,0,0,true,false,false};
    }
    result.valid=true;
    if(!ValidShotSchedule(result,timeline))return {};
    return result;
}

inline const ShotDecision* ShotAt(const ShotSchedule& schedule,
    double seconds) noexcept {
    if(!schedule.valid||!Finite(seconds)||seconds<0.0)return nullptr;
    for(std::size_t i=0;i<schedule.count;++i)
        if(schedule.shots[i].range.Contains(seconds))return &schedule.shots[i];
    return nullptr;
}

} // namespace latebrake::studio
