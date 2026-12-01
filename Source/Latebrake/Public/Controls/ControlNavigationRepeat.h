#pragma once

#include "Controls/ControlTypes.h"
#include <algorithm>
#include <cstdint>

namespace latebrake::controls
{
struct NavigationRepeatPolicy final
{
    double InitialDelaySeconds = 0.40;
    double RepeatIntervalSeconds = 0.10;
    double AcceleratedIntervalSeconds = 0.06;
    double AccelerationAfterSeconds = 1.5;
    double AxisPressThreshold = 0.55;
    double AxisReleaseThreshold = 0.30;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Finite(InitialDelaySeconds) && InitialDelaySeconds >= 0.1 && InitialDelaySeconds <= 2.0 &&
               Finite(RepeatIntervalSeconds) && RepeatIntervalSeconds >= 0.04 && RepeatIntervalSeconds <= 0.5 &&
               Finite(AcceleratedIntervalSeconds) && AcceleratedIntervalSeconds >= 0.03 &&
               AcceleratedIntervalSeconds <= RepeatIntervalSeconds &&
               Finite(AccelerationAfterSeconds) && AccelerationAfterSeconds >= InitialDelaySeconds &&
               AccelerationAfterSeconds <= 10.0 && Finite(AxisPressThreshold) &&
               Finite(AxisReleaseThreshold) && AxisPressThreshold >= 0.2 && AxisPressThreshold <= 0.95 &&
               AxisReleaseThreshold >= 0.0 && AxisReleaseThreshold < AxisPressThreshold;
    }
};

struct NavigationRepeatEvent final
{
    bool Pressed = false;
    bool Repeated = false;
    bool Released = false;
    double HeldSeconds = 0.0;
    std::uint64_t RepeatCount = 0;
    bool Valid = false;
};

class NavigationRepeater final
{
public:
    [[nodiscard]] bool Configure(NavigationRepeatPolicy policy) noexcept
    {
        if (!policy.Valid()) return false;
        Policy_ = policy;
        Reset();
        return true;
    }

    void Reset() noexcept
    {
        Held_ = false;
        PressedAt_ = 0.0;
        LastRepeatAt_ = 0.0;
        RepeatCount_ = 0;
        LastClock_ = 0.0;
    }

    [[nodiscard]] NavigationRepeatEvent Observe(double magnitude, double clockSeconds) noexcept
    {
        NavigationRepeatEvent event;
        if (!Policy_.Valid() || !Finite(magnitude) || !Finite(clockSeconds) ||
            clockSeconds < LastClock_) return event;
        LastClock_ = clockSeconds;
        const double value = std::abs(magnitude);
        if (!Held_)
        {
            if (value >= Policy_.AxisPressThreshold)
            {
                Held_ = true;
                PressedAt_ = clockSeconds;
                LastRepeatAt_ = clockSeconds;
                RepeatCount_ = 0;
                event.Pressed = true;
            }
        }
        else if (value <= Policy_.AxisReleaseThreshold)
        {
            Held_ = false;
            event.Released = true;
        }
        else
        {
            const double held = clockSeconds - PressedAt_;
            const double interval = held >= Policy_.AccelerationAfterSeconds ?
                Policy_.AcceleratedIntervalSeconds : Policy_.RepeatIntervalSeconds;
            if (held >= Policy_.InitialDelaySeconds &&
                clockSeconds - LastRepeatAt_ + ControlEpsilon >= interval)
            {
                LastRepeatAt_ = clockSeconds;
                ++RepeatCount_;
                event.Repeated = true;
            }
        }
        event.HeldSeconds = Held_ ? clockSeconds - PressedAt_ : 0.0;
        event.RepeatCount = RepeatCount_;
        event.Valid = true;
        return event;
    }

    [[nodiscard]] bool Held() const noexcept { return Held_; }
    [[nodiscard]] std::uint64_t RepeatCount() const noexcept { return RepeatCount_; }

private:
    NavigationRepeatPolicy Policy_{};
    bool Held_ = false;
    double PressedAt_ = 0.0;
    double LastRepeatAt_ = 0.0;
    std::uint64_t RepeatCount_ = 0;
    double LastClock_ = 0.0;
};

} // namespace latebrake::controls
