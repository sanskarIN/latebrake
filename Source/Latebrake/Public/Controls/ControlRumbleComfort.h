#pragma once

#include "Controls/ControlTypes.h"
#include <algorithm>
#include <cmath>

namespace latebrake::controls
{
struct RumbleComfortPolicy final
{
    double MasterScale = 1.0;
    double ImpactScale = 1.0;
    double SurfaceScale = 0.70;
    double EngineScale = 0.35;
    double MaximumContinuousSeconds = 2.5;
    double CooldownSeconds = 0.30;
    double MinimumPulse = 0.04;
    bool ReduceRapidPulses = false;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Finite(MasterScale) && MasterScale >= 0.0 && MasterScale <= 1.0 &&
               Finite(ImpactScale) && ImpactScale >= 0.0 && ImpactScale <= 1.0 &&
               Finite(SurfaceScale) && SurfaceScale >= 0.0 && SurfaceScale <= 1.0 &&
               Finite(EngineScale) && EngineScale >= 0.0 && EngineScale <= 1.0 &&
               Finite(MaximumContinuousSeconds) && MaximumContinuousSeconds >= 0.25 &&
               MaximumContinuousSeconds <= 10.0 && Finite(CooldownSeconds) &&
               CooldownSeconds >= 0.0 && CooldownSeconds <= 5.0 && Finite(MinimumPulse) &&
               MinimumPulse >= 0.0 && MinimumPulse <= 0.5;
    }
};

enum class RumbleChannel : std::uint8_t
{
    Impact,
    Surface,
    Engine,
    Ui
};

struct RumbleRequest final
{
    RumbleChannel Channel = RumbleChannel::Impact;
    double LowFrequency = 0.0;
    double HighFrequency = 0.0;
    double DurationSeconds = 0.0;
    double ClockSeconds = 0.0;
    bool Valid = false;
};

struct RumbleOutput final
{
    double LowFrequency = 0.0;
    double HighFrequency = 0.0;
    double DurationSeconds = 0.0;
    bool Suppressed = false;
    bool Clamped = false;
    bool Valid = false;
};

class RumbleComfortGovernor final
{
public:
    [[nodiscard]] bool Configure(RumbleComfortPolicy policy) noexcept
    {
        if (!policy.Valid()) return false;
        Policy_ = policy;
        Reset();
        return true;
    }

    void Reset() noexcept
    {
        ContinuousSeconds_ = 0.0;
        LastPulseClock_ = -1.0;
        LastClock_ = 0.0;
        SuppressedCount_ = 0;
    }

    [[nodiscard]] RumbleOutput Admit(const RumbleRequest& request) noexcept
    {
        RumbleOutput result;
        if (!Policy_.Valid() || !request.Valid || !Finite(request.LowFrequency) ||
            !Finite(request.HighFrequency) || !Finite(request.DurationSeconds) ||
            !Finite(request.ClockSeconds) || request.ClockSeconds < LastClock_ ||
            request.DurationSeconds <= 0.0 || request.DurationSeconds > 10.0)
            return result;
        LastClock_ = request.ClockSeconds;
        if (Policy_.MasterScale <= 0.0)
        {
            result.Suppressed = true;
            result.Valid = true;
            ++SuppressedCount_;
            return result;
        }
        if (LastPulseClock_ >= 0.0 &&
            request.ClockSeconds - LastPulseClock_ > Policy_.CooldownSeconds)
            ContinuousSeconds_ = 0.0;
        if (ContinuousSeconds_ >= Policy_.MaximumContinuousSeconds)
        {
            result.Suppressed = true;
            result.Valid = true;
            ++SuppressedCount_;
            return result;
        }
        double channelScale = 1.0;
        switch (request.Channel)
        {
        case RumbleChannel::Impact: channelScale = Policy_.ImpactScale; break;
        case RumbleChannel::Surface: channelScale = Policy_.SurfaceScale; break;
        case RumbleChannel::Engine: channelScale = Policy_.EngineScale; break;
        case RumbleChannel::Ui: channelScale = 0.5; break;
        }
        if (Policy_.ReduceRapidPulses && LastPulseClock_ >= 0.0 &&
            request.ClockSeconds - LastPulseClock_ < 0.08)
            channelScale *= 0.5;
        const double scale = Policy_.MasterScale * channelScale;
        result.LowFrequency = Clamp01(request.LowFrequency) * scale;
        result.HighFrequency = Clamp01(request.HighFrequency) * scale;
        result.DurationSeconds = std::min(request.DurationSeconds,
            Policy_.MaximumContinuousSeconds - ContinuousSeconds_);
        result.Clamped = result.LowFrequency != request.LowFrequency ||
                         result.HighFrequency != request.HighFrequency ||
                         result.DurationSeconds != request.DurationSeconds;
        if (result.LowFrequency < Policy_.MinimumPulse &&
            result.HighFrequency < Policy_.MinimumPulse)
        {
            result.LowFrequency = 0.0;
            result.HighFrequency = 0.0;
            result.Suppressed = true;
            ++SuppressedCount_;
        }
        else
        {
            ContinuousSeconds_ += result.DurationSeconds;
            LastPulseClock_ = request.ClockSeconds;
        }
        result.Valid = true;
        return result;
    }

    [[nodiscard]] std::uint64_t SuppressedCount() const noexcept { return SuppressedCount_; }
    [[nodiscard]] double ContinuousSeconds() const noexcept { return ContinuousSeconds_; }

private:
    RumbleComfortPolicy Policy_{};
    double ContinuousSeconds_ = 0.0;
    double LastPulseClock_ = -1.0;
    double LastClock_ = 0.0;
    std::uint64_t SuppressedCount_ = 0;
};

} // namespace latebrake::controls
