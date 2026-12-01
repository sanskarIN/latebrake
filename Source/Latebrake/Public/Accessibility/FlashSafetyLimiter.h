#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::accessibility
{
struct FlashPreferences final
{
    bool reducedFlash = false;
    double maximumPulseHz = 3.0;
    double maximumLuminanceDelta = 0.45;
    double minimumSteadySeconds = 0.12;

    bool Valid() const noexcept
    {
        return std::isfinite(maximumPulseHz) &&
               maximumPulseHz >= 0.5 &&
               maximumPulseHz <= 6.0 &&
               std::isfinite(maximumLuminanceDelta) &&
               maximumLuminanceDelta >= 0.05 &&
               maximumLuminanceDelta <= 1.0 &&
               std::isfinite(minimumSteadySeconds) &&
               minimumSteadySeconds >= 0.05 &&
               minimumSteadySeconds <= 1.0;
    }
};

struct FlashSample final
{
    double timestampSeconds = 0.0;
    double luminance = 0.0;

    bool Valid() const noexcept
    {
        return std::isfinite(timestampSeconds) &&
               timestampSeconds >= 0.0 &&
               std::isfinite(luminance) &&
               luminance >= 0.0 &&
               luminance <= 1.0;
    }
};

struct FlashDecision final
{
    double luminance = 0.0;
    bool changed = false;
    bool limitedByFrequency = false;
    bool limitedByMagnitude = false;
    bool valid = false;
};

class FlashSafetyLimiter final
{
public:
    void Reset(double luminance = 0.0) noexcept
    {
        initialized_ = std::isfinite(luminance) &&
            luminance >= 0.0 && luminance <= 1.0;
        current_ = initialized_ ? luminance : 0.0;
        lastChange_ = 0.0;
        transitions_ = {};
        transitionCount_ = 0;
    }

    FlashDecision Apply(
        const FlashPreferences& preferences,
        FlashSample requested) noexcept
    {
        FlashDecision decision;
        if (!preferences.Valid() || !requested.Valid())
        {
            return decision;
        }
        if (!initialized_)
        {
            initialized_ = true;
            current_ = requested.luminance;
            lastChange_ = requested.timestampSeconds;
            decision.luminance = current_;
            decision.changed = true;
            decision.valid = true;
            return decision;
        }
        if (requested.timestampSeconds < lastChange_)
        {
            return decision;
        }

        const double maxDelta = preferences.reducedFlash
            ? std::min(preferences.maximumLuminanceDelta, 0.22)
            : preferences.maximumLuminanceDelta;
        double target = requested.luminance;
        const double rawDelta = target - current_;
        if (std::abs(rawDelta) > maxDelta)
        {
            target = current_ + std::copysign(maxDelta, rawDelta);
            decision.limitedByMagnitude = true;
        }

        const double minInterval = std::max(
            preferences.minimumSteadySeconds,
            1.0 / (2.0 * preferences.maximumPulseHz));
        if (preferences.reducedFlash)
        {
            // Reduced-flash mode deliberately lowers change cadence further.
            if (requested.timestampSeconds - lastChange_ <
                std::max(minInterval, 0.25))
            {
                target = current_;
                decision.limitedByFrequency = true;
            }
        }
        else if (requested.timestampSeconds - lastChange_ < minInterval)
        {
            target = current_;
            decision.limitedByFrequency = true;
        }

        decision.changed = std::abs(target - current_) > 1e-9;
        if (decision.changed)
        {
            current_ = std::clamp(target, 0.0, 1.0);
            lastChange_ = requested.timestampSeconds;
            RecordTransition(lastChange_);
        }
        decision.luminance = current_;
        decision.valid = true;
        return decision;
    }

    int RecentTransitions(double nowSeconds, double windowSeconds) const noexcept
    {
        if (!std::isfinite(nowSeconds) ||
            !std::isfinite(windowSeconds) ||
            nowSeconds < 0.0 ||
            windowSeconds <= 0.0)
        {
            return 0;
        }
        int count = 0;
        for (std::size_t i = 0; i < transitionCount_; ++i)
        {
            if (transitions_[i] <= nowSeconds &&
                transitions_[i] >= nowSeconds - windowSeconds)
            {
                ++count;
            }
        }
        return count;
    }

private:
    void RecordTransition(double timestamp) noexcept
    {
        if (transitionCount_ < transitions_.size())
        {
            transitions_[transitionCount_++] = timestamp;
            return;
        }
        for (std::size_t i = 1; i < transitions_.size(); ++i)
        {
            transitions_[i - 1] = transitions_[i];
        }
        transitions_.back() = timestamp;
    }

    std::array<double, 32> transitions_{};
    std::size_t transitionCount_ = 0;
    double current_ = 0.0;
    double lastChange_ = 0.0;
    bool initialized_ = false;
};
} // namespace latebrake::accessibility
