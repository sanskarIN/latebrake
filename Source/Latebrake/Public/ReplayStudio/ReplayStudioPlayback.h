#pragma once
#include "ReplayStudio/ReplayStudioTimeline.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

enum class PlaybackAction : std::uint8_t {
    TogglePlay, Play, Pause, SeekStart, SeekEnd, StepBackward,
    StepForward, SpeedSlower, SpeedFaster, FocusNext, FocusPrevious
};

inline constexpr std::array<double,7> PlaybackRates{
    0.125,0.25,0.5,1.0,1.5,2.0,4.0
};

struct PlaybackState final {
    bool valid=false;
    bool playing=false;
    bool focusGranted=false;
    bool sourceOnly=true;
    bool mutatesGame=false;
    bool sceneCameraInstalled=false;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::uint64_t sequence=0;
    double startSeconds=0.0;
    double endSeconds=0.0;
    double cursorSeconds=0.0;
    int rateIndex=3;
    int focusSlot=0;
    std::uint64_t focusActor=0;
    std::uint64_t acceptedCommands=0;
    std::uint64_t rejectedCommands=0;
};

struct PlaybackCommand final {
    PlaybackAction action=PlaybackAction::Pause;
    std::uint64_t sequence=0;
    std::uint64_t attempt=0;
    double requestedSeconds=0.0;
    bool focusGranted=false;
};

class PlaybackController final {
public:
    void Reset() noexcept {
        state_={};
        lastWallSeconds_=0.0;
        haveWall_=false;
    }
    bool Bind(const Timeline& timeline) noexcept {
        Reset();
        if(!timeline.HasPlayback() || !timeline.Range().Valid())return false;
        state_.valid=true;
        state_.attempt=timeline.First()->attempt;
        state_.revision=timeline.First()->revision;
        state_.startSeconds=timeline.First()->activeSeconds;
        state_.endSeconds=timeline.Last()->activeSeconds;
        state_.cursorSeconds=state_.startSeconds;
        state_.focusActor=timeline.First()->cars[0].actor;
        state_.rateIndex=3;
        return true;
    }
    const PlaybackState& Read() const noexcept {return state_;}
    double Rate() const noexcept {
        return PlaybackRates[static_cast<std::size_t>(state_.rateIndex)];
    }
    double Fraction() const noexcept {
        return state_.valid ? Clamp01((state_.cursorSeconds-state_.startSeconds)/
                                     (state_.endSeconds-state_.startSeconds)):0.0;
    }
    bool GrantFocus(bool granted) noexcept {
        if(!state_.valid) return false;
        state_.focusGranted=granted;
        if(!granted) {
            state_.playing=false;
            haveWall_=false;
        }
        return true;
    }
    bool Seek(double seconds) noexcept {
        if(!state_.valid || !state_.focusGranted ||
           !Finite(seconds)||seconds<state_.startSeconds||
           seconds>state_.endSeconds) {
            ++state_.rejectedCommands;
            return false;
        }
        state_.cursorSeconds=seconds;
        state_.playing=false;
        haveWall_=false;
        ++state_.acceptedCommands;
        return true;
    }
    bool Command(const PlaybackCommand& command,
        const Timeline& timeline) noexcept {
        if(!state_.valid || !state_.focusGranted || !command.focusGranted ||
           command.attempt!=state_.attempt ||
           command.sequence<=state_.sequence ||
           !Compatible(timeline)) {
            ++state_.rejectedCommands;
            return false;
        }
        state_.sequence=command.sequence;
        haveWall_=false;
        bool accepted=true;
        switch(command.action) {
        case PlaybackAction::TogglePlay:
            state_.playing=!state_.playing;
            break;
        case PlaybackAction::Play:
            state_.playing=state_.cursorSeconds<state_.endSeconds;
            break;
        case PlaybackAction::Pause:
            state_.playing=false;
            break;
        case PlaybackAction::SeekStart:
            state_.cursorSeconds=state_.startSeconds;
            state_.playing=false;
            break;
        case PlaybackAction::SeekEnd:
            state_.cursorSeconds=state_.endSeconds;
            state_.playing=false;
            break;
        case PlaybackAction::StepBackward:
            state_.cursorSeconds=std::max(state_.startSeconds,state_.cursorSeconds-0.5);
            state_.playing=false;
            break;
        case PlaybackAction::StepForward:
            state_.cursorSeconds=std::min(state_.endSeconds,state_.cursorSeconds+0.5);
            state_.playing=false;
            break;
        case PlaybackAction::SpeedSlower:
            if(state_.rateIndex>0)--state_.rateIndex;
            else accepted=false;
            break;
        case PlaybackAction::SpeedFaster:
            if(state_.rateIndex+1<static_cast<int>(PlaybackRates.size()))
                ++state_.rateIndex;
            else accepted=false;
            break;
        case PlaybackAction::FocusNext:
            state_.focusSlot=(state_.focusSlot+1)%static_cast<int>(CarCount);
            state_.focusActor=timeline.First()->cars[static_cast<std::size_t>(state_.focusSlot)].actor;
            break;
        case PlaybackAction::FocusPrevious:
            state_.focusSlot=(state_.focusSlot+static_cast<int>(CarCount)-1)%
                static_cast<int>(CarCount);
            state_.focusActor=timeline.First()->cars[static_cast<std::size_t>(state_.focusSlot)].actor;
            break;
        }
        if(accepted) ++state_.acceptedCommands;
        else ++state_.rejectedCommands;
        return accepted;
    }
    bool Tick(double wallSeconds,const Timeline& timeline) noexcept {
        if(!state_.valid || !state_.focusGranted ||
           !Finite(wallSeconds) || wallSeconds<0.0 ||
           !Compatible(timeline)) {
            state_.playing=false;
            haveWall_=false;
            return false;
        }
        if(!haveWall_) {
            haveWall_=true;
            lastWallSeconds_=wallSeconds;
            return true;
        }
        const double dt=wallSeconds-lastWallSeconds_;
        lastWallSeconds_=wallSeconds;
        if(!Finite(dt) || dt<0.0 || dt>0.25) {
            state_.playing=false;
            haveWall_=false;
            return false;
        }
        if(state_.playing) {
            state_.cursorSeconds=std::min(state_.endSeconds,
                state_.cursorSeconds+dt*Rate());
            if(state_.cursorSeconds>=state_.endSeconds)
                state_.playing=false;
        }
        return true;
    }
    Observation Evaluate(const Timeline& timeline) const noexcept {
        if(!state_.valid||!Compatible(timeline))return {};
        return timeline.Evaluate(state_.cursorSeconds);
    }
private:
    bool Compatible(const Timeline& timeline) const noexcept {
        return timeline.HasPlayback() &&
            timeline.First()->attempt==state_.attempt &&
            timeline.First()->revision==state_.revision &&
            timeline.First()->activeSeconds==state_.startSeconds &&
            timeline.Last()->activeSeconds==state_.endSeconds &&
            timeline.First()->cars[static_cast<std::size_t>(state_.focusSlot)].actor==
                state_.focusActor;
    }
    PlaybackState state_{};
    double lastWallSeconds_=0.0;
    bool haveWall_=false;
};

} // namespace latebrake::studio
