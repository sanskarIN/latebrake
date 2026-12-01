#pragma once

#include "Vehicles/DriverInputSafety.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake
{
// Symmetric steering/combined-axis calibration. The inner deadzone removes
// center noise; outer deadzone reaches full authority before mechanical end
// travel. Center offset is bounded so calibration cannot turn a released
// stick into a large steering request.
struct AxisCalibration final
{
    double Center = 0.0;
    double InnerDeadzone = 0.08;
    double OuterDeadzone = 0.02;
    double Exponent = 1.0;
    double Gain = 1.0;
    bool Invert = false;

    bool Valid() const noexcept
    {
        return std::isfinite(Center) && std::abs(Center) <= 0.25 &&
               std::isfinite(InnerDeadzone) &&
               InnerDeadzone >= 0.0 && InnerDeadzone < 0.75 &&
               std::isfinite(OuterDeadzone) &&
               OuterDeadzone >= 0.0 && OuterDeadzone < 0.25 &&
               InnerDeadzone + OuterDeadzone < 0.95 &&
               std::isfinite(Exponent) &&
               Exponent >= 0.35 && Exponent <= 3.0 &&
               std::isfinite(Gain) && Gain >= 0.25 && Gain <= 2.0;
    }
};

struct TriggerCalibration final
{
    double Rest = 0.0;
    double Full = 1.0;
    double Deadzone = 0.03;
    double Exponent = 1.0;
    bool Invert = false;

    bool Valid() const noexcept
    {
        return std::isfinite(Rest) && std::isfinite(Full) &&
               Rest >= -1.0 && Rest <= 1.0 &&
               Full >= -1.0 && Full <= 1.0 &&
               std::abs(Full - Rest) >= 0.20 &&
               std::isfinite(Deadzone) && Deadzone >= 0.0 && Deadzone < 0.50 &&
               std::isfinite(Exponent) && Exponent >= 0.35 && Exponent <= 3.0;
    }
};

struct CalibratedAxisSample final
{
    double Value = 0.0;
    bool Valid = false;
    bool Saturated = false;
    bool InDeadzone = true;
};

inline CalibratedAxisSample ApplyAxisCalibration(
    double raw, const AxisCalibration& calibration) noexcept
{
    CalibratedAxisSample result;
    if (!std::isfinite(raw) || !calibration.Valid())
    {
        return result;
    }

    raw = SanitizeDriveAxis(raw);
    double centered = raw - calibration.Center;
    if (calibration.Invert)
    {
        centered = -centered;
    }
    centered = std::clamp(centered, -1.0, 1.0);

    const double magnitude = std::abs(centered);
    if (magnitude <= calibration.InnerDeadzone)
    {
        result.Valid = true;
        return result;
    }

    const double usable = 1.0 - calibration.InnerDeadzone -
                          calibration.OuterDeadzone;
    if (usable <= 0.0)
    {
        return result;
    }

    double normalized =
        (magnitude - calibration.InnerDeadzone) / usable;
    result.Saturated = normalized >= 1.0;
    normalized = std::clamp(normalized, 0.0, 1.0);
    const double curved = std::pow(normalized, calibration.Exponent);
    if (!std::isfinite(curved))
    {
        return {};
    }

    result.Value = std::copysign(
        std::clamp(curved * calibration.Gain, 0.0, 1.0), centered);
    result.Valid = true;
    result.InDeadzone = false;
    return result;
}

inline CalibratedAxisSample ApplyTriggerCalibration(
    double raw, const TriggerCalibration& calibration) noexcept
{
    CalibratedAxisSample result;
    if (!std::isfinite(raw) || !calibration.Valid())
    {
        return result;
    }

    const double span = calibration.Full - calibration.Rest;
    double normalized = (raw - calibration.Rest) / span;
    if (calibration.Invert)
    {
        normalized = 1.0 - normalized;
    }
    if (!std::isfinite(normalized))
    {
        return result;
    }

    result.Saturated = normalized >= 1.0;
    normalized = std::clamp(normalized, 0.0, 1.0);
    if (normalized <= calibration.Deadzone)
    {
        result.Valid = true;
        result.Value = 0.0;
        return result;
    }

    const double usable = 1.0 - calibration.Deadzone;
    normalized = (normalized - calibration.Deadzone) / usable;
    const double curved = std::pow(
        std::clamp(normalized, 0.0, 1.0), calibration.Exponent);
    if (!std::isfinite(curved))
    {
        return {};
    }

    result.Value = std::clamp(curved, 0.0, 1.0);
    result.Valid = true;
    result.InDeadzone = false;
    return result;
}

// Bounded, opt-in center estimator for a physically released stick. It never
// updates while samples exceed the declared stillness envelope and never
// shifts center by more than 0.25. The adapter decides when the device is
// known to be untouched; gameplay events cannot silently self-calibrate.
class AxisCenterEstimator final
{
public:
    static constexpr std::size_t RequiredSamples = 32;

    void Reset() noexcept
    {
        Samples = {};
        Count = 0;
        Sum = 0.0;
        Minimum = 1.0;
        Maximum = -1.0;
        Rejected = 0;
    }

    bool ObserveReleasedSample(double raw) noexcept
    {
        if (!std::isfinite(raw) || raw < -1.0 || raw > 1.0 ||
            std::abs(raw) > 0.30)
        {
            if (Rejected != std::numeric_limits<std::uint64_t>::max())
            {
                ++Rejected;
            }
            return false;
        }

        if (Count == RequiredSamples)
        {
            return false;
        }
        Samples[Count++] = raw;
        Sum += raw;
        Minimum = std::min(Minimum, raw);
        Maximum = std::max(Maximum, raw);
        return true;
    }

    bool Ready() const noexcept
    {
        return Count == RequiredSamples &&
               Maximum >= Minimum &&
               Maximum - Minimum <= 0.08;
    }

    bool Apply(AxisCalibration& target) const noexcept
    {
        if (!Ready() || !target.Valid())
        {
            return false;
        }
        const double estimated = Sum / static_cast<double>(Count);
        if (!std::isfinite(estimated) || std::abs(estimated) > 0.25)
        {
            return false;
        }
        AxisCalibration candidate = target;
        candidate.Center = estimated;
        if (!candidate.Valid())
        {
            return false;
        }
        target = candidate;
        return true;
    }

    std::size_t SampleCount() const noexcept { return Count; }
    std::uint64_t RejectedSamples() const noexcept { return Rejected; }

private:
    std::array<double, RequiredSamples> Samples{};
    std::size_t Count = 0;
    double Sum = 0.0;
    double Minimum = 1.0;
    double Maximum = -1.0;
    std::uint64_t Rejected = 0;
};
} // namespace latebrake
