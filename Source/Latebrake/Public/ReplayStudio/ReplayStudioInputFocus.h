#pragma once
#include "ReplayStudio/ReplayStudioPlayback.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

namespace latebrake::studio {

// Portable preview of keyboard/gamepad navigation policy. The caller owns
// the platform-native event and must mark input as local and focused.
// Playback controls never forward driving controls to a pawn.
enum class StudioKey : std::uint8_t {
    None, ArrowLeft, ArrowRight, ArrowUp, ArrowDown, Enter, Escape,
    Space, Home, End, PageUp, PageDown, Tab, ShiftTab,
    Digit1, Digit2, Digit3, Digit4, Digit5, Digit6, KeyH, KeyJ,
    KeyK, KeyL, KeyR, KeyS, KeyC, GamepadSouth, GamepadEast,
    GamepadWest, GamepadNorth, GamepadLeftShoulder,
    GamepadRightShoulder, GamepadLeftTrigger, GamepadRightTrigger
};

enum class StudioCommand : std::uint8_t {
    None, PlayPause, Pause, StepBack, StepForward, JumpStart, JumpEnd,
    NextClip, PreviousClip, NextFocus, PreviousFocus, SpeedUp,
    SpeedDown, OpenSettings, Close, NextControl, PreviousControl,
    ActivateControl, ToggleCaptions, ToggleTrails
};

enum class StudioFocusTarget : std::uint8_t {
    Timeline, PlayPause, StepBack, StepForward, Focus, Speed,
    Clips, View, Captions, Trails, Settings, Close, Count
};

struct StudioInputEvent final {
    std::uint64_t sequence=0;
    std::uint64_t attempt=0;
    double wallSeconds=0.0;
    StudioKey key=StudioKey::None;
    bool pressed=false;
    bool repeat=false;
    bool localController=false;
    bool menuVisible=false;
    bool windowFocused=false;
    bool textEditing=false;
    bool modalOpen=false;
};

struct StudioInputResult final {
    bool accepted=false;
    bool consumed=false;
    StudioCommand command=StudioCommand::None;
    StudioFocusTarget target=StudioFocusTarget::Timeline;
    std::uint64_t sequence=0;
    bool gameInputModified=false;
};

inline StudioCommand TranslateStudioKey(StudioKey key) noexcept {
    switch(key) {
    case StudioKey::ArrowLeft:
    case StudioKey::KeyJ:
    case StudioKey::GamepadLeftShoulder:
        return StudioCommand::StepBack;
    case StudioKey::ArrowRight:
    case StudioKey::KeyL:
    case StudioKey::GamepadRightShoulder:
        return StudioCommand::StepForward;
    case StudioKey::Space:
    case StudioKey::KeyK:
    case StudioKey::GamepadSouth:
        return StudioCommand::PlayPause;
    case StudioKey::Home: return StudioCommand::JumpStart;
    case StudioKey::End: return StudioCommand::JumpEnd;
    case StudioKey::PageUp:
    case StudioKey::GamepadLeftTrigger: return StudioCommand::PreviousClip;
    case StudioKey::PageDown:
    case StudioKey::KeyH:
    case StudioKey::GamepadRightTrigger: return StudioCommand::NextClip;
    case StudioKey::ArrowUp:
    case StudioKey::GamepadWest: return StudioCommand::PreviousFocus;
    case StudioKey::ArrowDown:
    case StudioKey::GamepadNorth: return StudioCommand::NextFocus;
    case StudioKey::KeyR: return StudioCommand::SpeedUp;
    case StudioKey::KeyS: return StudioCommand::SpeedDown;
    case StudioKey::KeyC: return StudioCommand::ToggleCaptions;
    case StudioKey::Escape:
    case StudioKey::GamepadEast: return StudioCommand::Close;
    case StudioKey::Tab: return StudioCommand::NextControl;
    case StudioKey::ShiftTab: return StudioCommand::PreviousControl;
    case StudioKey::Enter: return StudioCommand::ActivateControl;
    default: return StudioCommand::None;
    }
}

class StudioFocusController final {
public:
    void Reset() noexcept {
        attempt_=0;
        sequence_=0;
        lastKey_=StudioKey::None;
        lastWall_=-1.0;
        focus_=StudioFocusTarget::Timeline;
        visible_=false;
        windowFocused_=false;
        controlsEnabled_=false;
        accepted_=rejected_=0;
    }
    bool Bind(std::uint64_t attempt,bool menuVisible,bool windowFocused) noexcept {
        if(attempt==0 || !menuVisible) {
            Reset();
            return false;
        }
        if(attempt!=attempt_) {
            Reset();
            attempt_=attempt;
        }
        visible_=true;
        windowFocused_=windowFocused;
        controlsEnabled_=windowFocused;
        if(!windowFocused)lastWall_=-1.0;
        return true;
    }
    StudioFocusTarget Focus() const noexcept {return focus_;}
    std::uint64_t Accepted() const noexcept {return accepted_;}
    std::uint64_t Rejected() const noexcept {return rejected_;}
    bool Active() const noexcept {return visible_&&windowFocused_&&controlsEnabled_;}
    StudioInputResult Dispatch(const StudioInputEvent& e) noexcept {
        StudioInputResult result;
        result.target=focus_;
        result.sequence=e.sequence;
        if(!e.localController || !e.menuVisible || !e.windowFocused ||
           !visible_ || !Active() || !e.pressed || e.textEditing ||
           e.modalOpen || e.attempt!=attempt_ || e.sequence<=sequence_ ||
           !Finite(e.wallSeconds)||e.wallSeconds<0.0 ||
           (lastWall_>=0.0 && e.wallSeconds+0.0001<lastWall_)) {
            ++rejected_;
            return result;
        }
        const auto translated=TranslateStudioKey(e.key);
        if(translated==StudioCommand::None) {
            ++rejected_;
            return result;
        }
        if(e.repeat && translated!=StudioCommand::StepBack &&
           translated!=StudioCommand::StepForward &&
           translated!=StudioCommand::NextControl &&
           translated!=StudioCommand::PreviousControl) {
            ++rejected_;
            return result;
        }
        // Minimize double firing from noisy hardware repeat callbacks.
        if(e.repeat && lastKey_==e.key && lastWall_>=0.0 &&
           e.wallSeconds-lastWall_<0.09) {
            ++rejected_;
            return result;
        }
        sequence_=e.sequence;
        lastKey_=e.key;
        lastWall_=e.wallSeconds;
        if(translated==StudioCommand::NextControl)
            focus_=NextTarget(focus_);
        if(translated==StudioCommand::PreviousControl)
            focus_=PreviousTarget(focus_);
        result.accepted=true;
        result.consumed=true;
        result.command=translated;
        result.target=focus_;
        ++accepted_;
        return result;
    }
    bool SetFocus(StudioFocusTarget target) noexcept {
        if(!Active()||target>=StudioFocusTarget::Count)return false;
        focus_=target;
        return true;
    }
    static StudioFocusTarget NextTarget(StudioFocusTarget x) noexcept {
        return static_cast<StudioFocusTarget>(
            (static_cast<unsigned>(x)+1u)%
            static_cast<unsigned>(StudioFocusTarget::Count));
    }
    static StudioFocusTarget PreviousTarget(StudioFocusTarget x) noexcept {
        const unsigned count=static_cast<unsigned>(StudioFocusTarget::Count);
        return static_cast<StudioFocusTarget>((static_cast<unsigned>(x)+count-1u)%count);
    }
private:
    std::uint64_t attempt_=0;
    std::uint64_t sequence_=0;
    StudioKey lastKey_=StudioKey::None;
    double lastWall_=-1.0;
    StudioFocusTarget focus_=StudioFocusTarget::Timeline;
    bool visible_=false;
    bool windowFocused_=false;
    bool controlsEnabled_=false;
    std::uint64_t accepted_=0;
    std::uint64_t rejected_=0;
};

inline std::optional<PlaybackAction> ToPlaybackAction(
    StudioCommand command) noexcept {
    switch(command) {
    case StudioCommand::PlayPause:return PlaybackAction::TogglePlay;
    case StudioCommand::Pause:return PlaybackAction::Pause;
    case StudioCommand::StepBack:return PlaybackAction::StepBackward;
    case StudioCommand::StepForward:return PlaybackAction::StepForward;
    case StudioCommand::JumpStart:return PlaybackAction::SeekStart;
    case StudioCommand::JumpEnd:return PlaybackAction::SeekEnd;
    case StudioCommand::NextFocus:return PlaybackAction::FocusNext;
    case StudioCommand::PreviousFocus:return PlaybackAction::FocusPrevious;
    case StudioCommand::SpeedUp:return PlaybackAction::SpeedFaster;
    case StudioCommand::SpeedDown:return PlaybackAction::SpeedSlower;
    default:return std::nullopt;
    }
}

inline bool DispatchStudioPlayback(const StudioInputResult& routed,
    PlaybackController& playback,const Timeline& timeline) noexcept {
    if(!routed.accepted||!routed.consumed)return false;
    const auto action=ToPlaybackAction(routed.command);
    if(!action)return false;
    return playback.Command({*action,routed.sequence,
        playback.Read().attempt,0.0,true},timeline);
}

} // namespace latebrake::studio
