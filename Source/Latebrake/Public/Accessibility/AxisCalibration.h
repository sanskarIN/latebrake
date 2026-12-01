#pragma once

#include "Accessibility/ControlTypes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

namespace latebrake::accessibility
{
struct AxisSampleWindow final
{
    static constexpr std::size_t Capacity = 64;
    std::array<double, Capacity> samples{};
    std::size_t count = 0;
    std::size_t cursor = 0;

    bool Push(double sample) noexcept
    {
        if (!std::isfinite(sample))
        {
            return false;
        }
        samples[cursor] = sample;
        cursor = (cursor + 1) % Capacity;
        if (count < Capacity)
        {
            ++count;
        }
        return true;
    }

    void Reset() noexcept
    {
        samples = {};
        count = 0;
        cursor = 0;
    }

    double Minimum() const noexcept
    {
        if (count == 0)
        {
            return 0.0;
        }
        double result = std::numeric_limits<double>::infinity();
        for (std::size_t i = 0; i < count; ++i)
        {
            result = std::min(result, samples[i]);
        }
        return result;
    }

    double Maximum() const noexcept
    {
        if (count == 0)
        {
            return 0.0;
        }
        double result = -std::numeric_limits<double>::infinity();
        for (std::size_t i = 0; i < count; ++i)
        {
            result = std::max(result, samples[i]);
        }
        return result;
    }

    double Mean() const noexcept
    {
        if (count == 0)
        {
            return 0.0;
        }
        double sum = 0.0;
        for (std::size_t i = 0; i < count; ++i)
        {
            sum += samples[i];
        }
        return sum / static_cast<double>(count);
    }

    double MeanAbsoluteDeviation() const noexcept
    {
        if (count == 0)
        {
            return 0.0;
        }
        const double mean = Mean();
        double sum = 0.0;
        for (std::size_t i = 0; i < count; ++i)
        {
            sum += std::abs(samples[i] - mean);
        }
        return sum / static_cast<double>(count);
    }
};

struct CalibrationEstimate final
{
    AxisCalibration calibration{};
    bool enoughSamples = false;
    bool centered = false;
    bool fullRangeObserved = false;
    double observedMinimum = 0.0;
    double observedMaximum = 0.0;
    double observedCenter = 0.0;
    double noiseEstimate = 0.0;
};

inline double NormalizeRawAxis(double raw, const AxisCalibration& calibration) noexcept
{
    if (!std::isfinite(raw) || !calibration.Valid())
    {
        return 0.0;
    }
    const double lowerSpan = calibration.physicalCenter - calibration.physicalMinimum;
    const double upperSpan = calibration.physicalMaximum - calibration.physicalCenter;
    double normalized = 0.0;
    if (raw < calibration.physicalCenter)
    {
        normalized = -(calibration.physicalCenter - raw) / lowerSpan;
    }
    else
    {
        normalized = (raw - calibration.physicalCenter) / upperSpan;
    }
    normalized = std::clamp(normalized, -1.0, 1.0);
    return calibration.inverted ? -normalized : normalized;
}

inline double ApplyDeadzone(double normalized, double inner, double outer) noexcept
{
    if (!std::isfinite(normalized) ||
        !std::isfinite(inner) ||
        !std::isfinite(outer) ||
        inner < 0.0 ||
        outer < 0.0 ||
        inner + outer >= 1.0)
    {
        return 0.0;
    }
    const double sign = normalized < 0.0 ? -1.0 : 1.0;
    const double magnitude = std::clamp(std::abs(normalized), 0.0, 1.0);
    if (magnitude <= inner)
    {
        return 0.0;
    }
    const double usable = 1.0 - inner - outer;
    if (usable <= 0.0)
    {
        return 0.0;
    }
    const double remapped = std::clamp((magnitude - inner) / usable, 0.0, 1.0);
    return sign * remapped;
}

inline double ApplyResponseCurve(double value, double exponent, double sensitivity) noexcept
{
    if (!std::isfinite(value) ||
        !std::isfinite(exponent) ||
        !std::isfinite(sensitivity) ||
        exponent < 0.25 ||
        exponent > 4.0 ||
        sensitivity <= 0.0 ||
        sensitivity > 4.0)
    {
        return 0.0;
    }
    const double sign = value < 0.0 ? -1.0 : 1.0;
    const double curved = std::pow(std::clamp(std::abs(value), 0.0, 1.0), exponent);
    return sign * std::clamp(curved * sensitivity, 0.0, 1.0);
}

inline double CalibratedAxis(double raw, const AxisCalibration& calibration) noexcept
{
    if (!calibration.Valid())
    {
        return 0.0;
    }
    const double normalized = NormalizeRawAxis(raw, calibration);
    const double deadzoned = ApplyDeadzone(
        normalized, calibration.innerDeadzone, calibration.outerDeadzone);
    return ApplyResponseCurve(
        deadzoned, calibration.exponent, calibration.sensitivity);
}

inline AxisCalibration WithRecommendedDeadzone(
    const AxisCalibration& calibration,
    double noiseEstimate) noexcept
{
    if (!calibration.Valid() ||
        !std::isfinite(noiseEstimate) ||
        noiseEstimate < 0.0)
    {
        return calibration;
    }
    AxisCalibration result = calibration;
    const double lowerSpan = calibration.physicalCenter - calibration.physicalMinimum;
    const double upperSpan = calibration.physicalMaximum - calibration.physicalCenter;
    const double span = std::min(lowerSpan, upperSpan);
    if (span <= 0.0)
    {
        return calibration;
    }
    const double normalizedNoise = std::clamp(noiseEstimate / span, 0.0, 0.4);
    result.innerDeadzone = std::clamp(
        std::max(result.innerDeadzone, normalizedNoise * 2.5), 0.0, 0.35);
    if (result.innerDeadzone + result.outerDeadzone >= 0.98)
    {
        result.outerDeadzone = std::max(0.0, 0.97 - result.innerDeadzone);
    }
    return result;
}

class AxisCalibrationSession final
{
public:
    void Reset() noexcept
    {
        rest_.Reset();
        travel_.Reset();
        seenNegative_ = false;
        seenPositive_ = false;
    }

    bool ObserveRest(double raw) noexcept
    {
        return rest_.Push(raw);
    }

    bool ObserveTravel(double raw) noexcept
    {
        if (!travel_.Push(raw))
        {
            return false;
        }
        const double center = rest_.count > 0 ? rest_.Mean() : 0.0;
        seenNegative_ = seenNegative_ || raw < center;
        seenPositive_ = seenPositive_ || raw > center;
        return true;
    }

    CalibrationEstimate Estimate() const noexcept
    {
        CalibrationEstimate result;
        result.enoughSamples = rest_.count >= 8 && travel_.count >= 12;
        if (!result.enoughSamples)
        {
            return result;
        }
        result.observedCenter = rest_.Mean();
        result.noiseEstimate = rest_.MeanAbsoluteDeviation();
        result.observedMinimum = std::min(rest_.Minimum(), travel_.Minimum());
        result.observedMaximum = std::max(rest_.Maximum(), travel_.Maximum());
        result.centered =
            result.observedCenter > result.observedMinimum &&
            result.observedCenter < result.observedMaximum;
        const double lowSpan = result.observedCenter - result.observedMinimum;
        const double highSpan = result.observedMaximum - result.observedCenter;
        result.fullRangeObserved =
            result.centered &&
            seenNegative_ &&
            seenPositive_ &&
            lowSpan > 0.15 &&
            highSpan > 0.15;
        if (!result.fullRangeObserved)
        {
            return result;
        }
        AxisCalibration calibration;
        calibration.physicalMinimum = result.observedMinimum;
        calibration.physicalCenter = result.observedCenter;
        calibration.physicalMaximum = result.observedMaximum;
        calibration.innerDeadzone = 0.04;
        calibration.outerDeadzone = 0.02;
        calibration.sensitivity = 1.0;
        calibration.exponent = 1.0;
        calibration = WithRecommendedDeadzone(calibration, result.noiseEstimate);
        if (calibration.Valid())
        {
            result.calibration = calibration;
        }
        return result;
    }

    std::size_t RestSamples() const noexcept { return rest_.count; }
    std::size_t TravelSamples() const noexcept { return travel_.count; }

private:
    AxisSampleWindow rest_{};
    AxisSampleWindow travel_{};
    bool seenNegative_ = false;
    bool seenPositive_ = false;
};

struct AxisFilterState final
{
    double output = 0.0;
    bool initialized = false;
};

inline double FilterAxis(
    AxisFilterState& state,
    double target,
    double deltaSeconds,
    double risePerSecond,
    double fallPerSecond) noexcept
{
    if (!std::isfinite(target))
    {
        state = {};
        return 0.0;
    }
    target = std::clamp(target, -1.0, 1.0);
    if (!std::isfinite(deltaSeconds) ||
        deltaSeconds <= 0.0 ||
        deltaSeconds > 1.0 ||
        !std::isfinite(risePerSecond) ||
        !std::isfinite(fallPerSecond) ||
        risePerSecond <= 0.0 ||
        fallPerSecond <= 0.0)
    {
        return state.initialized ? state.output : 0.0;
    }
    if (!state.initialized)
    {
        state.output = target;
        state.initialized = true;
        return state.output;
    }
    const bool increasingMagnitude = std::abs(target) > std::abs(state.output);
    const double rate = increasingMagnitude ? risePerSecond : fallPerSecond;
    const double maximumStep = std::min(2.0, rate * deltaSeconds);
    const double delta = std::clamp(
        target - state.output, -maximumStep, maximumStep);
    state.output = std::clamp(state.output + delta, -1.0, 1.0);
    return state.output;
}

inline void ResetAxisFilter(AxisFilterState& state) noexcept
{
    state = {};
}
} // namespace latebrake::accessibility
