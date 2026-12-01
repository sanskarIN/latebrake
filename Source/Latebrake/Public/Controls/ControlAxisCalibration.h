#pragma once

#include "Controls/ControlResponseCurve.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

namespace latebrake::controls
{
inline AxisCalibration DefaultCenteredStickCalibration() noexcept
{
    AxisCalibration c;
    c.Raw = {-1.0, 0.0, 1.0};
    c.InnerDeadzone = 0.08;
    c.OuterDeadzone = 0.02;
    c.Centered = true;
    c.Validated = false;
    return c;
}

inline AxisCalibration DefaultTriggerCalibration() noexcept
{
    AxisCalibration c;
    c.Raw = {0.0, 0.001, 1.0};
    c.InnerDeadzone = 0.03;
    c.OuterDeadzone = 0.02;
    c.Centered = false;
    c.Validated = false;
    return c;
}

inline constexpr std::size_t CalibrationSampleCapacity = 512;

struct CalibrationSample final
{
    double Raw = 0.0;
    double ClockSeconds = 0.0;
    bool AtRest = false;
    bool Valid = false;
};

struct CalibrationObservation final
{
    double Minimum = std::numeric_limits<double>::infinity();
    double Maximum = -std::numeric_limits<double>::infinity();
    double RestMean = 0.0;
    double RestDeviation = 0.0;
    double Travel = 0.0;
    std::size_t Samples = 0;
    std::size_t RestSamples = 0;
    bool SpansNegative = false;
    bool SpansPositive = false;
    bool StableRest = false;
    bool Valid = false;
};

class AxisCalibrationRecorder final
{
public:
    void Reset() noexcept
    {
        Samples_ = {};
        Count_ = 0;
        Next_ = 0;
        Rejected_ = 0;
        LastClock_ = -1.0;
    }

    [[nodiscard]] bool Observe(double raw, double clockSeconds, bool atRest) noexcept
    {
        if (!Finite(raw) || !Finite(clockSeconds) || clockSeconds < 0.0 ||
            (LastClock_ >= 0.0 && clockSeconds <= LastClock_))
        {
            ++Rejected_;
            return false;
        }
        CalibrationSample sample{raw, clockSeconds, atRest, true};
        Samples_[Next_] = sample;
        Next_ = (Next_ + 1) % CalibrationSampleCapacity;
        Count_ = std::min(Count_ + 1, CalibrationSampleCapacity);
        LastClock_ = clockSeconds;
        return true;
    }

    [[nodiscard]] std::size_t Size() const noexcept { return Count_; }
    [[nodiscard]] std::uint64_t Rejected() const noexcept { return Rejected_; }

    [[nodiscard]] const CalibrationSample* OldestFirst(std::size_t index) const noexcept
    {
        if (index >= Count_) return nullptr;
        const std::size_t oldest = (Next_ + CalibrationSampleCapacity - Count_) %
                                   CalibrationSampleCapacity;
        return &Samples_[(oldest + index) % CalibrationSampleCapacity];
    }

    [[nodiscard]] CalibrationObservation Review() const noexcept
    {
        CalibrationObservation result;
        if (Count_ < 4) return result;
        double restSum = 0.0;
        double restSquared = 0.0;
        for (std::size_t i = 0; i < Count_; ++i)
        {
            const auto* sample = OldestFirst(i);
            if (!sample || !sample->Valid || !Finite(sample->Raw)) return {};
            result.Minimum = std::min(result.Minimum, sample->Raw);
            result.Maximum = std::max(result.Maximum, sample->Raw);
            if (sample->AtRest)
            {
                restSum += sample->Raw;
                restSquared += sample->Raw * sample->Raw;
                ++result.RestSamples;
            }
        }
        result.Samples = Count_;
        result.Travel = result.Maximum - result.Minimum;
        result.SpansNegative = result.Minimum < -0.15;
        result.SpansPositive = result.Maximum > 0.15;
        if (result.RestSamples > 0)
        {
            result.RestMean = restSum / static_cast<double>(result.RestSamples);
            const double meanSquare = restSquared / static_cast<double>(result.RestSamples);
            result.RestDeviation = std::sqrt(std::max(0.0,
                meanSquare - result.RestMean * result.RestMean));
            result.StableRest = result.RestSamples >= 3 && result.RestDeviation <= 0.04;
        }
        result.Valid = Finite(result.Minimum) && Finite(result.Maximum) &&
                       Finite(result.RestMean) && Finite(result.RestDeviation) &&
                       result.Travel > ControlEpsilon;
        return result;
    }

private:
    std::array<CalibrationSample, CalibrationSampleCapacity> Samples_{};
    std::size_t Count_ = 0;
    std::size_t Next_ = 0;
    std::uint64_t Rejected_ = 0;
    double LastClock_ = -1.0;
};

inline AxisCalibration BuildCalibration(const CalibrationObservation& observation,
                                        bool centeredAxis,
                                        bool inverted = false) noexcept
{
    AxisCalibration calibration;
    if (!observation.Valid || observation.Samples < 4) return calibration;
    calibration.Centered = centeredAxis;
    calibration.Inverted = inverted;
    if (centeredAxis)
    {
        const double center = observation.RestSamples > 0 ? observation.RestMean :
                              0.5 * (observation.Minimum + observation.Maximum);
        if (!(observation.Minimum < center && center < observation.Maximum)) return calibration;
        calibration.Raw = {observation.Minimum, center, observation.Maximum};
        const double normalizedNoise = observation.RestSamples > 0 ?
            observation.RestDeviation / std::max(ControlEpsilon,
                0.5 * observation.Travel) : 0.0;
        calibration.InnerDeadzone = std::clamp(normalizedNoise * 3.0 + 0.015, 0.015, 0.20);
    }
    else
    {
        const double span = observation.Travel;
        calibration.Raw = {observation.Minimum,
            observation.Minimum + std::max(ControlEpsilon, span * 0.001),
            observation.Maximum};
        calibration.InnerDeadzone = 0.02;
    }
    calibration.OuterDeadzone = 0.02;
    calibration.SaturationLow = 0.0;
    calibration.SaturationHigh = 1.0;
    calibration.Validated = calibration.Valid() && (!centeredAxis || observation.StableRest);
    return calibration;
}

inline double NormalizeRawAxis(double raw, const AxisCalibration& calibration) noexcept
{
    if (!calibration.Valid() || !Finite(raw)) return 0.0;
    double normalized = 0.0;
    if (calibration.Centered)
    {
        if (raw >= calibration.Raw.Center)
        {
            const double span = calibration.Raw.Maximum - calibration.Raw.Center;
            normalized = span > ControlEpsilon ? (raw - calibration.Raw.Center) / span : 0.0;
        }
        else
        {
            const double span = calibration.Raw.Center - calibration.Raw.Minimum;
            normalized = span > ControlEpsilon ? (raw - calibration.Raw.Center) / span : 0.0;
        }
        normalized = ClampSigned(normalized);
    }
    else
    {
        normalized = Clamp01((raw - calibration.Raw.Minimum) /
                             (calibration.Raw.Maximum - calibration.Raw.Minimum));
    }
    if (calibration.Inverted)
        normalized = calibration.Centered ? -normalized : 1.0 - normalized;
    return normalized;
}

inline double ApplyDeadzone(double value, const AxisCalibration& calibration) noexcept
{
    if (!calibration.Valid() || !Finite(value)) return 0.0;
    if (calibration.Centered)
    {
        const double sign = value < 0.0 ? -1.0 : 1.0;
        const double magnitude = std::abs(ClampSigned(value));
        if (magnitude <= calibration.InnerDeadzone) return 0.0;
        const double outerStart = 1.0 - calibration.OuterDeadzone;
        if (magnitude >= outerStart) return sign;
        const double span = outerStart - calibration.InnerDeadzone;
        return sign * Clamp01((magnitude - calibration.InnerDeadzone) /
                              std::max(ControlEpsilon, span));
    }
    const double v = Clamp01(value);
    if (v <= calibration.InnerDeadzone) return 0.0;
    const double outerStart = 1.0 - calibration.OuterDeadzone;
    if (v >= outerStart) return 1.0;
    return Clamp01((v - calibration.InnerDeadzone) /
                   std::max(ControlEpsilon, outerStart - calibration.InnerDeadzone));
}

struct AxisPipelineResult final
{
    double Raw = 0.0;
    double Normalized = 0.0;
    double Deadzoned = 0.0;
    double Curved = 0.0;
    bool CalibrationValidated = false;
    bool CurveMonotonic = false;
    bool Valid = false;
};

inline AxisPipelineResult EvaluateAxis(double raw,
                                       const AxisCalibration& calibration,
                                       CurveParameters curve) noexcept
{
    AxisPipelineResult result;
    result.Raw = raw;
    if (!calibration.Valid() || !curve.Valid() || !Finite(raw)) return result;
    result.Normalized = NormalizeRawAxis(raw, calibration);
    result.Deadzoned = ApplyDeadzone(result.Normalized, calibration);
    const auto eval = EvaluateCurve(result.Deadzoned, curve);
    if (!eval.Valid) return result;
    result.Curved = calibration.Centered ? eval.Output : Clamp01(eval.Output);
    result.CalibrationValidated = calibration.Validated;
    result.CurveMonotonic = eval.Monotonic;
    result.Valid = Finite(result.Curved);
    return result;
}

struct CalibrationQuality final
{
    double RestNoise = 1.0;
    double Coverage = 0.0;
    double CenterBias = 1.0;
    bool FullTravelObserved = false;
    bool Stable = false;
    bool Valid = false;
};

inline CalibrationQuality ReviewCalibrationQuality(const CalibrationObservation& observation,
                                                   bool centered) noexcept
{
    CalibrationQuality result;
    if (!observation.Valid) return result;
    result.RestNoise = observation.RestDeviation;
    result.Coverage = std::clamp(observation.Travel / 2.0, 0.0, 1.0);
    result.CenterBias = centered ? std::abs(observation.RestMean) : 0.0;
    result.FullTravelObserved = centered ?
        (observation.SpansNegative && observation.SpansPositive && result.Coverage >= 0.75) :
        observation.Travel >= 0.75;
    result.Stable = (!centered || observation.StableRest) && result.RestNoise <= 0.05;
    result.Valid = Finite(result.RestNoise) && Finite(result.Coverage) &&
                   Finite(result.CenterBias);
    return result;
}

} // namespace latebrake::controls
