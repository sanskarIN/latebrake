#pragma once

#include "Input/ControlEventNormalizer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace latebrake
{
struct HumanControlFrame final
{
    std::uint64_t Revision = 0;
    std::uint64_t LastSequence = 0;
    double LastEventSeconds = 0.0;
    double Steering = 0.0;
    double Throttle = 0.0;
    double Brake = 0.0;
    bool Handbrake = false;
    bool Nitro = false;
    bool LookBack = false;
    bool PausePressed = false;
    bool RecoverPressed = false;
    bool RestartPressed = false;
    bool CameraNextPressed = false;
    bool GhostEnabled = false;
    bool Fresh = false;

    bool Finite() const noexcept
    {
        return std::isfinite(LastEventSeconds) &&
               std::isfinite(Steering) &&
               std::isfinite(Throttle) &&
               std::isfinite(Brake) &&
               Steering >= -1.0 && Steering <= 1.0 &&
               Throttle >= 0.0 && Throttle <= 1.0 &&
               Brake >= 0.0 && Brake <= 1.0;
    }
};

class HumanControlFrameAccumulator final
{
public:
    void Reset() noexcept
    {
        State = {};
    }

    void BeginFrame() noexcept
    {
        State.PausePressed = false;
        State.RecoverPressed = false;
        State.RestartPressed = false;
        State.CameraNextPressed = false;
        State.Fresh = false;
    }

    bool Apply(const ControlIntent& intent) noexcept
    {
        if (!intent.Valid ||
            intent.Sequence <= State.LastSequence ||
            !std::isfinite(intent.MonotonicSeconds) ||
            intent.MonotonicSeconds < State.LastEventSeconds ||
            !TraitsFor(intent.Action).Driving)
        {
            return false;
        }

        switch (intent.Action)
        {
            case InputAction::Steer:
                State.Steering =
                    std::clamp(intent.Value, -1.0, 1.0);
                break;
            case InputAction::Throttle:
                State.Throttle =
                    std::clamp(intent.Value, 0.0, 1.0);
                break;
            case InputAction::Brake:
                State.Brake =
                    std::clamp(intent.Value, 0.0, 1.0);
                break;
            case InputAction::Handbrake:
                State.Handbrake = intent.Pressed;
                break;
            case InputAction::Nitro:
                State.Nitro = intent.Pressed;
                break;
            case InputAction::LookBack:
                State.LookBack = intent.Toggled || intent.Pressed;
                break;
            case InputAction::Pause:
                State.PausePressed = intent.Pressed;
                break;
            case InputAction::Recover:
                State.RecoverPressed = intent.Pressed;
                break;
            case InputAction::Restart:
                State.RestartPressed = intent.Pressed;
                break;
            case InputAction::CameraNext:
                State.CameraNextPressed = intent.Pressed;
                break;
            case InputAction::GhostToggle:
                State.GhostEnabled = intent.Toggled;
                break;
            default:
                return false;
        }

        State.LastSequence = intent.Sequence;
        State.LastEventSeconds = intent.MonotonicSeconds;
        State.Fresh = true;
        if (State.Revision != std::numeric_limits<std::uint64_t>::max())
        {
            ++State.Revision;
        }
        return State.Finite();
    }

    bool ExpireStale(double nowSeconds, double maximumAgeSeconds) noexcept
    {
        if (!std::isfinite(nowSeconds) ||
            !std::isfinite(maximumAgeSeconds) ||
            maximumAgeSeconds <= 0.0 ||
            nowSeconds < State.LastEventSeconds)
        {
            return false;
        }
        if (nowSeconds - State.LastEventSeconds <= maximumAgeSeconds)
        {
            return false;
        }
        NeutralizeHeld();
        return true;
    }

    void NeutralizeHeld() noexcept
    {
        State.Steering = 0.0;
        State.Throttle = 0.0;
        State.Brake = 0.0;
        State.Handbrake = false;
        State.Nitro = false;
        State.LookBack = false;
        State.Fresh = false;
        if (State.Revision != std::numeric_limits<std::uint64_t>::max())
        {
            ++State.Revision;
        }
    }

    const HumanControlFrame& Read() const noexcept
    {
        return State;
    }

private:
    HumanControlFrame State{};
};
} // namespace latebrake
