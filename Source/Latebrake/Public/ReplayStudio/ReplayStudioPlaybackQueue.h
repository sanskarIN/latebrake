#pragma once
#include "ReplayStudio/ReplayStudioHighlights.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::studio {

enum class QueueControl : std::uint8_t {
    Play, Pause, Toggle, Next, Previous, Restart,
    SeekWithinClip, SetRate, ChangeFocus, Stop
};

struct QueueInput final {
    QueueControl action=QueueControl::Toggle;
    std::uint64_t sequence=0;
    std::uint64_t attempt=0;
    double wallSeconds=0.0;
    double numeric=0.0;
    int focusSlot=-1;
    bool locallyFocused=false;
    bool resultsVisible=false;
};

struct PlaybackQueueItem final {
    bool valid=false;
    std::uint64_t sourceFrame=0;
    EventType event=EventType::BrakingOnset;
    int focusSlot=-1;
    TimeRange sourceRange{};
    unsigned priority=0;
    double representativeSeconds=0.0;
    bool mayEditNativeActors=false;
};

struct PlaybackQueueState final {
    bool valid=false;
    bool playing=false;
    std::uint64_t attempt=0;
    std::uint64_t lastSequence=0;
    double lastWallSeconds=0.0;
    double sourceCursorSeconds=0.0;
    double rate=1.0;
    std::size_t selected=0;
    std::size_t items=0;
    int focusSlot=-1;
    bool hasWall=false;
    bool nativeCameraInstalled=false;
    bool raceClockModified=false;
};

class PlaybackQueue final {
public:
    void Reset() noexcept {
        state_={};
        items_={};
    }
    bool Bind(const HighlightList& suggestions,const Timeline& frames) noexcept {
        Reset();
        if(!suggestions.valid||!frames.HasPlayback()||
           suggestions.attempt!=frames.First()->attempt||
           suggestions.count>MaximumHighlightSuggestions)return false;
        for(std::size_t i=0;i<suggestions.count;++i) {
            const auto& item=suggestions.items[i];
            if(!ValidHighlight(item,frames))continue;
            auto& target=items_[state_.items++];
            target.valid=true;
            target.sourceFrame=item.sourceFrame;
            target.event=item.sourceEvent;
            target.focusSlot=item.focusSlot;
            target.sourceRange=item.range;
            target.priority=item.priority;
            target.representativeSeconds=item.representativeSeconds;
        }
        if(state_.items==0)return false;
        state_.valid=true;
        state_.attempt=suggestions.attempt;
        state_.selected=0;
        state_.sourceCursorSeconds=items_[0].sourceRange.start;
        state_.focusSlot=items_[0].focusSlot;
        return true;
    }
    const PlaybackQueueState& State() const noexcept{return state_;}
    const PlaybackQueueItem* Item(std::size_t index) const noexcept {
        return index<state_.items?&items_[index]:nullptr;
    }
    const PlaybackQueueItem* Selected() const noexcept {
        return Item(state_.selected);
    }
    bool Accept(const QueueInput& command) noexcept {
        if(!state_.valid||command.sequence==0||
           command.sequence<=state_.lastSequence||
           command.attempt!=state_.attempt||!command.locallyFocused||
           !command.resultsVisible||!Finite(command.wallSeconds)||
           command.wallSeconds<0.0||!Selected())return false;
        PlaybackQueueState next=state_;
        switch(command.action) {
        case QueueControl::Play:
            if(next.sourceCursorSeconds>=Selected()->sourceRange.end)return false;
            next.playing=true;next.hasWall=false;break;
        case QueueControl::Pause:
            next.playing=false;next.hasWall=false;break;
        case QueueControl::Toggle:
            if(!next.playing&&next.sourceCursorSeconds>=Selected()->sourceRange.end)
                return false;
            next.playing=!next.playing;next.hasWall=false;break;
        case QueueControl::Stop:
            next.playing=false;next.hasWall=false;
            next.sourceCursorSeconds=Selected()->sourceRange.start;break;
        case QueueControl::Next:
            if(next.selected+1>=next.items)return false;
            ++next.selected;next.sourceCursorSeconds=items_[next.selected].sourceRange.start;
            next.focusSlot=items_[next.selected].focusSlot;
            next.playing=false;next.hasWall=false;break;
        case QueueControl::Previous:
            if(next.selected==0)return false;
            --next.selected;next.sourceCursorSeconds=items_[next.selected].sourceRange.start;
            next.focusSlot=items_[next.selected].focusSlot;
            next.playing=false;next.hasWall=false;break;
        case QueueControl::Restart:
            next.sourceCursorSeconds=Selected()->sourceRange.start;
            next.playing=false;next.hasWall=false;break;
        case QueueControl::SeekWithinClip:
            if(!Finite(command.numeric)||command.numeric<0.0||
               command.numeric>1.0)return false;
            next.sourceCursorSeconds=Selected()->sourceRange.start+
                command.numeric*Selected()->sourceRange.Duration();
            next.playing=false;next.hasWall=false;break;
        case QueueControl::SetRate:
            if(!Finite(command.numeric)||command.numeric<0.25||
               command.numeric>2.0)return false;
            next.rate=command.numeric;next.hasWall=false;break;
        case QueueControl::ChangeFocus:
            if(!ValidSlot(command.focusSlot))return false;
            next.focusSlot=command.focusSlot;next.playing=false;
            next.hasWall=false;break;
        }
        next.lastSequence=command.sequence;
        state_=next;
        return true;
    }
    bool Tick(double wallSeconds,bool locallyFocused,
        bool resultsVisible) noexcept {
        if(!state_.valid||!Selected()||!locallyFocused||
           !resultsVisible||!Finite(wallSeconds)||wallSeconds<0.0) {
            Pause();return false;
        }
        if(!state_.playing){state_.hasWall=false;return true;}
        if(!state_.hasWall) {
            state_.hasWall=true;
            state_.lastWallSeconds=wallSeconds;
            return true;
        }
        const double dt=wallSeconds-state_.lastWallSeconds;
        if(!Finite(dt)||dt<0.0||dt>0.25) {
            Pause();return false;
        }
        state_.lastWallSeconds=wallSeconds;
        state_.sourceCursorSeconds=std::min(Selected()->sourceRange.end,
            state_.sourceCursorSeconds+dt*state_.rate);
        if(state_.sourceCursorSeconds>=Selected()->sourceRange.end) {
            state_.playing=false;
            state_.hasWall=false;
        }
        return true;
    }
    void Pause() noexcept {state_.playing=false;state_.hasWall=false;}
    void OnFocusLost() noexcept {Pause();}
    void OnMenuClosed() noexcept {Pause();}
    void OnRestart() noexcept {Reset();}
    Observation Evaluate(const Timeline& timeline) const noexcept {
        if(!state_.valid||!timeline.HasPlayback()||!Selected()||
           timeline.First()->attempt!=state_.attempt)return {};
        const double time=state_.sourceCursorSeconds;
        if(!Selected()->sourceRange.Contains(time))return {};
        return timeline.Evaluate(time);
    }
private:
    PlaybackQueueState state_{};
    std::array<PlaybackQueueItem,MaximumHighlightSuggestions> items_{};
};

inline bool PlaybackQueueConsistent(const PlaybackQueue& queue) noexcept {
    const auto& state=queue.State();
    if(!state.valid||state.attempt==0||state.items==0||
       state.items>MaximumHighlightSuggestions||
       state.selected>=state.items||!Finite(state.rate)||
       state.rate<0.25||state.rate>2.0)return false;
    const auto* selected=queue.Selected();
    if(!selected||!selected->valid||
       !selected->sourceRange.Contains(state.sourceCursorSeconds)||
       !ValidSlot(state.focusSlot))return false;
    return !state.nativeCameraInstalled&&!state.raceClockModified;
}

} // namespace latebrake::studio
