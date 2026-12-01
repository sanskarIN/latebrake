#pragma once

#include "Input/ControlEventNormalizer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace latebrake
{
struct MenuRepeatConfig final
{
    double InitialDelaySeconds = 0.40;
    double RepeatIntervalSeconds = 0.12;
    double MinimumIntervalSeconds = 0.06;
    double AccelerationPerRepeat = 0.004;
    std::uint32_t MaximumRepeatsPerHold = 100;

    bool Valid() const noexcept
    {
        return std::isfinite(InitialDelaySeconds) &&
               InitialDelaySeconds >= 0.15 && InitialDelaySeconds <= 1.5 &&
               std::isfinite(RepeatIntervalSeconds) &&
               RepeatIntervalSeconds >= 0.05 &&
               RepeatIntervalSeconds <= 0.75 &&
               std::isfinite(MinimumIntervalSeconds) &&
               MinimumIntervalSeconds >= 0.03 &&
               MinimumIntervalSeconds <= RepeatIntervalSeconds &&
               std::isfinite(AccelerationPerRepeat) &&
               AccelerationPerRepeat >= 0.0 &&
               AccelerationPerRepeat <= 0.05 &&
               MaximumRepeatsPerHold > 0 &&
               MaximumRepeatsPerHold <= 1000;
    }
};

struct MenuRepeatPulse final
{
    InputAction Action = InputAction::MenuNext;
    std::uint32_t RepeatIndex = 0;
    bool Initial = false;
    bool Valid = false;
};

class MenuRepeatPolicy final
{
public:
    explicit MenuRepeatPolicy(MenuRepeatConfig config = {}) noexcept
        : Config(config.Valid() ? config : MenuRepeatConfig{})
    {
    }

    void Reset() noexcept
    {
        Held = false;
        Action = InputAction::MenuNext;
        PressSeconds = 0.0;
        NextSeconds = 0.0;
        RepeatCount = 0;
        LastSequence = 0;
    }

    MenuRepeatPulse Observe(const ControlIntent& intent) noexcept
    {
        MenuRepeatPulse pulse;
        if (!intent.Valid || intent.Sequence <= LastSequence ||
            !TraitsFor(intent.Action).Menu ||
            !std::isfinite(intent.MonotonicSeconds) ||
            intent.MonotonicSeconds < 0.0)
        {
            return pulse;
        }
        LastSequence = intent.Sequence;

        if (!TraitsFor(intent.Action).Repeatable)
        {
            if (intent.Pressed && !intent.RepeatedByPlatform)
            {
                return {intent.Action, 0, true, true};
            }
            return pulse;
        }

        if (!intent.Pressed || intent.Value == 0.0)
        {
            if (Held && intent.Action == Action)
            {
                ResetHold();
            }
            return pulse;
        }

        if (intent.RepeatedByPlatform)
        {
            // LateBrake owns repeat timing. OS repeat frequency cannot alter
            // menu navigation speed or create device-dependent double steps.
            return pulse;
        }

        if (!Held || intent.Action != Action)
        {
            Held = true;
            Action = intent.Action;
            PressSeconds = intent.MonotonicSeconds;
            NextSeconds = PressSeconds + Config.InitialDelaySeconds;
            RepeatCount = 0;
            return {Action, 0, true, true};
        }
        return pulse;
    }

    MenuRepeatPulse Tick(double nowSeconds) noexcept
    {
        MenuRepeatPulse pulse;
        if (!Held || !std::isfinite(nowSeconds) ||
            nowSeconds < PressSeconds ||
            nowSeconds + 1.0e-9 < NextSeconds ||
            RepeatCount >= Config.MaximumRepeatsPerHold)
        {
            return pulse;
        }

        ++RepeatCount;
        const double interval = std::max(
            Config.MinimumIntervalSeconds,
            Config.RepeatIntervalSeconds -
                Config.AccelerationPerRepeat *
                    static_cast<double>(RepeatCount - 1));
        NextSeconds = nowSeconds + interval;
        pulse.Action = Action;
        pulse.RepeatIndex = RepeatCount;
        pulse.Initial = false;
        pulse.Valid = true;
        return pulse;
    }

    bool IsHeld() const noexcept { return Held; }
    std::uint32_t Repeats() const noexcept { return RepeatCount; }

private:
    void ResetHold() noexcept
    {
        Held = false;
        PressSeconds = 0.0;
        NextSeconds = 0.0;
        RepeatCount = 0;
    }

    MenuRepeatConfig Config{};
    bool Held = false;
    InputAction Action = InputAction::MenuNext;
    double PressSeconds = 0.0;
    double NextSeconds = 0.0;
    std::uint32_t RepeatCount = 0;
    std::uint64_t LastSequence = 0;
};
} // namespace latebrake
