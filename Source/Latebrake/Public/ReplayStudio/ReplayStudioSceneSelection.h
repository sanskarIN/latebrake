#pragma once
#include "ReplayStudio/ReplayStudioSchematicCanvas.h"
#include "ReplayStudio/ReplayStudioSession.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

// Pointer-to-source binding for a replay-only 2D map. No click grants a
// gameplay command or selects an authoritative race position.
struct SceneSelectionPolicy final {
    double hitRadiusPx=14.0;
    double clockSnapToleranceSeconds=0.08;
    std::size_t maximumCandidateFrames=240;
    bool allowTrailSelect=true;
    bool Valid() const noexcept {
        return Finite(hitRadiusPx)&&hitRadiusPx>=3.0&&hitRadiusPx<=50.0&&
            Finite(clockSnapToleranceSeconds)&&
            clockSnapToleranceSeconds>=0.01&&clockSnapToleranceSeconds<=1.0&&
            maximumCandidateFrames>=2&&maximumCandidateFrames<=MaximumSamples;
    }
};

struct SceneSourceHit final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::uint64_t actor=0;
    std::uint64_t sourceFrame=0;
    int focus=-1;
    double sourceSeconds=0.0;
    double screenDistancePx=0.0;
    double observedSpeedKmh=0.0;
    double acceptedRoadConfidence=0.0;
    bool selectedTrail=false;
    bool exactSourceSample=false;
    bool movesPhysicalActor=false;
    bool changesRaceOrder=false;
};

inline bool ValidSceneSourceHit(const SceneSourceHit& hit) noexcept {
    return hit.valid&&hit.attempt!=0&&hit.revision!=0&&
        hit.actor!=0&&hit.sourceFrame!=0&&ValidSlot(hit.focus)&&
        Finite(hit.sourceSeconds)&&hit.sourceSeconds>0.0&&
        Finite(hit.screenDistancePx)&&hit.screenDistancePx>=0.0&&
        Finite(hit.observedSpeedKmh)&&hit.observedSpeedKmh>=0.0&&
        Finite(hit.acceptedRoadConfidence)&&hit.acceptedRoadConfidence>=0.8&&
        hit.acceptedRoadConfidence<=1.0&&hit.exactSourceSample&&
        !hit.movesPhysicalActor&&!hit.changesRaceOrder;
}

// Nearest projected accepted source *sample* is selected. Interpolated
// marker positions are never presented as an actually captured frame.
inline SceneSourceHit PickReplaySceneSource(const Timeline& timeline,
    SchematicRect map,double x,double y,SceneSelectionPolicy policy={},
    int restrictedSlot=-1,TimeRange sourceWindow={}) noexcept {
    SceneSourceHit result;
    if(!timeline.HasPlayback()||!map.Valid()||
       !map.Contains(x,y)||!policy.Valid()||
       (restrictedSlot!=-1&&!ValidSlot(restrictedSlot)))return result;
    if(sourceWindow.Valid()&&sourceWindow.end<timeline.First()->activeSeconds)
        return result;
    if(sourceWindow.Valid()&&sourceWindow.start>timeline.Last()->activeSeconds)
        return result;
    const std::size_t begin=timeline.Size()>policy.maximumCandidateFrames?
        timeline.Size()-policy.maximumCandidateFrames:0;
    double best=std::numeric_limits<double>::infinity();
    for(std::size_t index=begin;index<timeline.Size();++index) {
        const Frame* frame=timeline.At(index);
        if(!frame||ValidateFrame(*frame)!=Reject::None)return {};
        if(sourceWindow.Valid()&&!sourceWindow.Contains(frame->activeSeconds))continue;
        for(std::size_t slot=0;slot<CarCount;++slot) {
            if(restrictedSlot>=0&&static_cast<int>(slot)!=restrictedSlot)continue;
            const auto& car=frame->cars[slot];
            const auto location=ProjectSchematic(car.position,map);
            if(!map.Contains(location.x,location.y))continue;
            const double distance=std::hypot(location.x-x,location.y-y);
            // Deterministic tie-break: later frame, then lower slot. A newer
            // sample is more relevant to a recent-replay UI, not race order.
            if(distance>policy.hitRadiusPx ||
               (result.valid&&distance>best+1e-9))continue;
            if(result.valid&&std::abs(distance-best)<=1e-9&&
               frame->sourceFrame==result.sourceFrame&&
               static_cast<int>(slot)>=result.focus)continue;
            result.valid=true;
            result.attempt=frame->attempt;
            result.revision=frame->revision;
            result.actor=car.actor;
            result.sourceFrame=frame->sourceFrame;
            result.focus=static_cast<int>(slot);
            result.sourceSeconds=frame->activeSeconds;
            result.screenDistancePx=distance;
            result.observedSpeedKmh=SpeedKmh(Length(car.velocity));
            result.acceptedRoadConfidence=car.roadConfidence;
            result.selectedTrail=policy.allowTrailSelect;
            result.exactSourceSample=true;
            best=distance;
        }
    }
    return result;
}

struct SceneSelectionState final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::uint64_t lastInputSequence=0;
    int selectedSlot=-1;
    double selectedSourceSeconds=0.0;
    std::uint64_t sourceFrame=0;
    bool hadFocus=false;
    bool hadResultsMenu=false;
    bool controlsRace=false;
};

class ReplaySceneSelectionController final {
public:
    void Reset() noexcept {state_={};}
    SceneSelectionState State() const noexcept {return state_;}
    void LoseFocus() noexcept {Reset();}
    void CloseResults() noexcept {Reset();}
    bool Select(SceneSourceHit hit,std::uint64_t sequence,
        bool localFocus,bool resultsVisible,bool nativeReplayMatches) noexcept {
        if(!localFocus||!resultsVisible||!nativeReplayMatches){
            Reset();return false;
        }
        if(!ValidSceneSourceHit(hit)||sequence==0||
           (state_.valid&&sequence<=state_.lastInputSequence)||
           (state_.valid&&(hit.attempt!=state_.attempt||
             hit.revision!=state_.revision)))return false;
        state_.valid=true;
        state_.attempt=hit.attempt;
        state_.revision=hit.revision;
        state_.lastInputSequence=sequence;
        state_.selectedSlot=hit.focus;
        state_.selectedSourceSeconds=hit.sourceSeconds;
        state_.sourceFrame=hit.sourceFrame;
        state_.hadFocus=localFocus;
        state_.hadResultsMenu=resultsVisible;
        return true;
    }
    bool IsBound(const Timeline& timeline) const noexcept {
        if(!state_.valid||!timeline.HasPlayback()||
           state_.attempt!=timeline.First()->attempt||
           state_.revision!=timeline.First()->revision)return false;
        const auto index=timeline.FindFrame(state_.sourceFrame);
        return index&&timeline.At(*index)->activeSeconds==
            state_.selectedSourceSeconds&&
            timeline.At(*index)->cars[static_cast<std::size_t>(state_.selectedSlot)].actor!=0;
    }
private:
    SceneSelectionState state_{};
};

} // namespace latebrake::studio
