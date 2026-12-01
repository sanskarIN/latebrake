#pragma once
#include "ReplayStudio/ReplayStudioClips.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

struct MontageSegment final {
    bool valid=false;
    std::uint64_t clipId=0;
    std::uint64_t sourceFirstFrame=0;
    std::uint64_t sourceLastFrame=0;
    int focusSlot=0;
    double playbackRate=1.0;
    double editedStartSeconds=0.0;
    double editedEndSeconds=0.0;
    TimeRange sourceRange{};
    bool blendIntoNext=false;
    bool sceneMutation=false;
};

struct MontageTimeline final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::size_t count=0;
    double durationSeconds=0.0;
    std::array<MontageSegment,MaximumClips> segments{};
    bool changesRaceTiming=false;
    bool changesRaceProgress=false;
    const MontageSegment* At(std::size_t index) const noexcept {
        return index<count?&segments[index]:nullptr;
    }
};

inline MontageTimeline AssembleMontage(const ClipSequence& clips,
    const Timeline& timeline) noexcept {
    MontageTimeline result;
    if(!ValidClipSequence(clips,timeline)||clips.count==0)return result;
    result.attempt=clips.attempt;
    result.revision=clips.revision;
    for(std::size_t i=0;i<clips.count;++i) {
        const auto& clip=clips.clips[i];
        MontageSegment segment;
        segment.valid=true;
        segment.clipId=clip.id;
        segment.sourceFirstFrame=clip.firstFrame;
        segment.sourceLastFrame=clip.lastFrame;
        segment.sourceRange=clip.range;
        segment.focusSlot=clip.focus;
        segment.playbackRate=clip.speed;
        segment.editedStartSeconds=result.durationSeconds;
        segment.editedEndSeconds=result.durationSeconds+clip.EditedDuration();
        if(!Finite(segment.editedEndSeconds)||
           segment.editedEndSeconds<=segment.editedStartSeconds ||
           segment.editedEndSeconds>MaximumSeconds)return {};
        result.durationSeconds=segment.editedEndSeconds;
        result.segments[result.count++]=segment;
    }
    result.valid=true;
    return result;
}

struct MontageFrame final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::uint64_t clipId=0;
    std::size_t segmentIndex=0;
    double editedSeconds=0.0;
    double sourceSeconds=0.0;
    int focusSlot=-1;
    Observation observed{};
    bool simulatesCollision=false;
    bool changesOfficialClock=false;
};

inline MontageFrame EvaluateMontage(const MontageTimeline& montage,
    const Timeline& timeline,double editedSeconds) noexcept {
    MontageFrame result;
    if(!montage.valid||!timeline.HasPlayback()||montage.count==0||
       montage.attempt!=timeline.First()->attempt||
       montage.revision!=timeline.First()->revision||
       !Finite(editedSeconds)||editedSeconds<0.0||
       editedSeconds>montage.durationSeconds)return result;
    std::size_t i=0;
    while(i+1<montage.count &&
          editedSeconds>=montage.segments[i].editedEndSeconds)
        ++i;
    const auto& segment=montage.segments[i];
    if(!segment.valid||segment.sceneMutation)return result;
    const double local=std::clamp(editedSeconds-segment.editedStartSeconds,
        0.0,segment.editedEndSeconds-segment.editedStartSeconds);
    const double source=std::clamp(segment.sourceRange.start+
        local*segment.playbackRate,segment.sourceRange.start,
        segment.sourceRange.end);
    auto observed=timeline.Evaluate(source);
    if(!ValidObservation(observed))return result;
    result.valid=true;
    result.attempt=montage.attempt;
    result.clipId=segment.clipId;
    result.segmentIndex=i;
    result.editedSeconds=editedSeconds;
    result.sourceSeconds=source;
    result.focusSlot=segment.focusSlot;
    result.observed=observed;
    return result;
}

class MontagePlayer final {
public:
    void Reset() noexcept {
        positionSeconds_=0.0;
        lastWallSeconds_=0.0;
        playing_=false;
        haveWall_=false;
        boundAttempt_=0;
        boundRevision_=0;
        boundCount_=0;
        boundDuration_=0.0;
    }
    bool Bind(const MontageTimeline& timeline) noexcept {
        Reset();
        if(!timeline.valid||timeline.count==0||
           !Finite(timeline.durationSeconds)||timeline.durationSeconds<=0.0)
            return false;
        boundAttempt_=timeline.attempt;
        boundRevision_=timeline.revision;
        boundCount_=timeline.count;
        boundDuration_=timeline.durationSeconds;
        return true;
    }
    bool Compatible(const MontageTimeline& timeline) const noexcept {
        return timeline.valid && timeline.attempt==boundAttempt_&&
            timeline.revision==boundRevision_&&timeline.count==boundCount_&&
            timeline.durationSeconds==boundDuration_&&boundAttempt_!=0;
    }
    double Position() const noexcept {return positionSeconds_;}
    bool Playing() const noexcept {return playing_;}
    bool Seek(double editedSeconds,const MontageTimeline& timeline,
        bool focused) noexcept {
        if(!focused||!Compatible(timeline)||!Finite(editedSeconds)||
           editedSeconds<0.0||editedSeconds>boundDuration_)return false;
        positionSeconds_=editedSeconds;
        playing_=false;
        haveWall_=false;
        return true;
    }
    bool Play(const MontageTimeline& timeline,bool focused) noexcept {
        if(!focused||!Compatible(timeline)||positionSeconds_>=boundDuration_)
            return false;
        playing_=true;
        haveWall_=false;
        return true;
    }
    void Pause() noexcept {playing_=false;haveWall_=false;}
    bool Tick(double wallSeconds,const MontageTimeline& timeline,
        bool focused) noexcept {
        if(!focused||!Compatible(timeline)||!Finite(wallSeconds)||
           wallSeconds<0.0) {
            Pause();return false;
        }
        if(!haveWall_) {
            haveWall_=true;
            lastWallSeconds_=wallSeconds;
            return true;
        }
        const double dt=wallSeconds-lastWallSeconds_;
        lastWallSeconds_=wallSeconds;
        if(!Finite(dt)||dt<0.0||dt>0.25) {
            Pause();return false;
        }
        if(playing_) {
            positionSeconds_=std::min(boundDuration_,positionSeconds_+dt);
            if(positionSeconds_>=boundDuration_)playing_=false;
        }
        return true;
    }
    MontageFrame ReadFrame(const MontageTimeline& montage,
        const Timeline& timeline) const noexcept {
        if(!Compatible(montage))return {};
        return EvaluateMontage(montage,timeline,positionSeconds_);
    }
private:
    double positionSeconds_=0.0;
    double lastWallSeconds_=0.0;
    double boundDuration_=0.0;
    std::uint64_t boundAttempt_=0;
    std::uint64_t boundRevision_=0;
    std::size_t boundCount_=0;
    bool playing_=false;
    bool haveWall_=false;
};

} // namespace latebrake::studio
