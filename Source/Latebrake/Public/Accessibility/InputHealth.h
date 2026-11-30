#pragma once

#include "Accessibility/ControlTypes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::accessibility
{
enum class InputHealthIssue : std::uint8_t
{
    None,
    AxisDrift,
    AxisStuck,
    AxisChatter,
    ButtonStuck,
    ButtonChatter,
    InvalidSample,
    TimeRegression,
};

struct InputHealthSample final
{
    SignalId signal{};
    double analog = 0.0;
    bool pressed = false;
    double timestampSeconds = 0.0;

    bool Valid() const noexcept
    {
        return signal.Valid() &&
               std::isfinite(analog) &&
               analog >= -1.0 &&
               analog <= 1.0 &&
               std::isfinite(timestampSeconds) &&
               timestampSeconds >= 0.0;
    }
};

struct InputHealthReport final
{
    InputHealthIssue issue = InputHealthIssue::None;
    SignalId signal{};
    double observedMagnitude = 0.0;
    double durationSeconds = 0.0;
    std::uint32_t transitions = 0;
    bool warning = false;

    bool Healthy() const noexcept
    {
        return issue == InputHealthIssue::None;
    }
};

class SignalHealthMonitor final
{
public:
    void Reset() noexcept
    {
        signal_ = {};
        initialized_ = false;
        lastAnalog_ = 0.0;
        lastPressed_ = false;
        firstTimestamp_ = 0.0;
        lastTimestamp_ = 0.0;
        stableSince_ = 0.0;
        transitionWindowStart_ = 0.0;
        transitions_ = 0;
        neutralSamples_ = 0;
        activeSamples_ = 0;
        absoluteNeutralSum_ = 0.0;
    }

    InputHealthReport Observe(const InputHealthSample& sample) noexcept
    {
        if (!sample.Valid())
        {
            return {
                InputHealthIssue::InvalidSample,
                sample.signal,
                0.0,
                0.0,
                transitions_,
                true,
            };
        }
        if (initialized_ && sample.timestampSeconds < lastTimestamp_)
        {
            return {
                InputHealthIssue::TimeRegression,
                sample.signal,
                std::abs(sample.analog),
                lastTimestamp_ - sample.timestampSeconds,
                transitions_,
                true,
            };
        }
        if (!initialized_ || !(sample.signal == signal_))
        {
            Reset();
            signal_ = sample.signal;
            initialized_ = true;
            firstTimestamp_ = sample.timestampSeconds;
            lastTimestamp_ = sample.timestampSeconds;
            stableSince_ = sample.timestampSeconds;
            transitionWindowStart_ = sample.timestampSeconds;
            lastAnalog_ = sample.analog;
            lastPressed_ = sample.pressed;
            AccumulateNeutral(sample);
            return {};
        }

        const double delta = sample.timestampSeconds - lastTimestamp_;
        const bool changed =
            sample.signal.kind == InputSignalKind::Axis
                ? std::abs(sample.analog - lastAnalog_) >= AxisTransitionEpsilon
                : sample.pressed != lastPressed_;
        if (changed)
        {
            ++transitions_;
            stableSince_ = sample.timestampSeconds;
        }
        if (sample.timestampSeconds - transitionWindowStart_ > ChatterWindowSeconds)
        {
            transitions_ = changed ? 1u : 0u;
            transitionWindowStart_ = sample.timestampSeconds;
        }

        lastTimestamp_ = sample.timestampSeconds;
        lastAnalog_ = sample.analog;
        lastPressed_ = sample.pressed;
        AccumulateNeutral(sample);

        if (sample.signal.kind == InputSignalKind::Axis)
        {
            if (transitions_ >= AxisChatterTransitions)
            {
                return {
                    InputHealthIssue::AxisChatter,
                    signal_,
                    std::abs(sample.analog),
                    sample.timestampSeconds - transitionWindowStart_,
                    transitions_,
                    true,
                };
            }
            const double stableDuration = sample.timestampSeconds - stableSince_;
            if (std::abs(sample.analog) >= AxisStuckMagnitude &&
                stableDuration >= AxisStuckSeconds)
            {
                return {
                    InputHealthIssue::AxisStuck,
                    signal_,
                    std::abs(sample.analog),
                    stableDuration,
                    transitions_,
                    true,
                };
            }
            if (neutralSamples_ >= MinimumNeutralSamples)
            {
                const double meanNeutral =
                    absoluteNeutralSum_ / static_cast<double>(neutralSamples_);
                if (meanNeutral >= AxisDriftMean)
                {
                    return {
                        InputHealthIssue::AxisDrift,
                        signal_,
                        meanNeutral,
                        sample.timestampSeconds - firstTimestamp_,
                        transitions_,
                        true,
                    };
                }
            }
        }
        else
        {
            if (transitions_ >= ButtonChatterTransitions)
            {
                return {
                    InputHealthIssue::ButtonChatter,
                    signal_,
                    sample.pressed ? 1.0 : 0.0,
                    sample.timestampSeconds - transitionWindowStart_,
                    transitions_,
                    true,
                };
            }
            const double stableDuration = sample.timestampSeconds - stableSince_;
            if (sample.pressed && stableDuration >= ButtonStuckSeconds)
            {
                return {
                    InputHealthIssue::ButtonStuck,
                    signal_,
                    1.0,
                    stableDuration,
                    transitions_,
                    true,
                };
            }
        }
        (void)delta;
        return {};
    }

    std::size_t NeutralSamples() const noexcept { return neutralSamples_; }
    std::size_t ActiveSamples() const noexcept { return activeSamples_; }

private:
    void AccumulateNeutral(const InputHealthSample& sample) noexcept
    {
        if (sample.signal.kind != InputSignalKind::Axis)
        {
            return;
        }
        if (std::abs(sample.analog) <= NeutralObservationCeiling)
        {
            ++neutralSamples_;
            absoluteNeutralSum_ += std::abs(sample.analog);
        }
        else
        {
            ++activeSamples_;
        }
    }

    static constexpr double AxisTransitionEpsilon = 0.08;
    static constexpr double ChatterWindowSeconds = 0.75;
    static constexpr std::uint32_t AxisChatterTransitions = 12;
    static constexpr std::uint32_t ButtonChatterTransitions = 8;
    static constexpr double AxisStuckMagnitude = 0.92;
    static constexpr double AxisStuckSeconds = 4.0;
    static constexpr double ButtonStuckSeconds = 6.0;
    static constexpr double NeutralObservationCeiling = 0.3;
    static constexpr std::size_t MinimumNeutralSamples = 24;
    static constexpr double AxisDriftMean = 0.08;

    SignalId signal_{};
    bool initialized_ = false;
    double lastAnalog_ = 0.0;
    bool lastPressed_ = false;
    double firstTimestamp_ = 0.0;
    double lastTimestamp_ = 0.0;
    double stableSince_ = 0.0;
    double transitionWindowStart_ = 0.0;
    std::uint32_t transitions_ = 0;
    std::size_t neutralSamples_ = 0;
    std::size_t activeSamples_ = 0;
    double absoluteNeutralSum_ = 0.0;
};
} // namespace latebrake::accessibility
