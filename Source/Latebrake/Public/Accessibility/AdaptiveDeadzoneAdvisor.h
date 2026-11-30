#pragma once

#include "Accessibility/AxisCalibration.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace latebrake::accessibility
{
struct DeadzoneAdvice final
{
    double currentDeadzone = 0.0;
    double recommendedDeadzone = 0.0;
    double meanNeutralMagnitude = 0.0;
    double peakNeutralMagnitude = 0.0;
    std::size_t samples = 0;
    bool enoughEvidence = false;
    bool increaseRecommended = false;
    bool decreaseRecommended = false;
};

class DeadzoneAdvisor final
{
public:
    static constexpr std::size_t Capacity = 128;

    void Reset() noexcept
    {
        samples_ = {};
        count_ = 0;
        cursor_ = 0;
    }

    bool ObserveNeutral(double calibratedWithoutDeadzone) noexcept
    {
        if (!std::isfinite(calibratedWithoutDeadzone) ||
            std::abs(calibratedWithoutDeadzone) > MaximumNeutralObservation)
        {
            return false;
        }
        samples_[cursor_] = std::abs(calibratedWithoutDeadzone);
        cursor_ = (cursor_ + 1) % samples_.size();
        if (count_ < samples_.size())
        {
            ++count_;
        }
        return true;
    }

    DeadzoneAdvice Advise(const AxisCalibration& calibration) const noexcept
    {
        DeadzoneAdvice result;
        result.currentDeadzone = calibration.innerDeadzone;
        result.samples = count_;
        if (!calibration.Valid() || count_ < MinimumEvidence)
        {
            return result;
        }
        double sum = 0.0;
        double peak = 0.0;
        for (std::size_t i = 0; i < count_; ++i)
        {
            sum += samples_[i];
            peak = std::max(peak, samples_[i]);
        }
        result.meanNeutralMagnitude = sum / static_cast<double>(count_);
        result.peakNeutralMagnitude = peak;
        result.enoughEvidence = true;

        const double evidenceFloor =
            std::max(result.meanNeutralMagnitude * 2.5, peak * 1.15);
        const double recommended =
            std::clamp(evidenceFloor, 0.01, MaximumRecommendedDeadzone);
        result.recommendedDeadzone = recommended;
        result.increaseRecommended =
            recommended > calibration.innerDeadzone + ChangeThreshold;
        result.decreaseRecommended =
            recommended + ChangeThreshold < calibration.innerDeadzone &&
            peak < calibration.innerDeadzone * 0.45;
        return result;
    }

    AxisCalibration ApplyAdvice(
        const AxisCalibration& calibration,
        const DeadzoneAdvice& advice,
        bool userConfirmed) const noexcept
    {
        if (!userConfirmed ||
            !calibration.Valid() ||
            !advice.enoughEvidence ||
            !std::isfinite(advice.recommendedDeadzone))
        {
            return calibration;
        }
        AxisCalibration result = calibration;
        result.innerDeadzone =
            std::clamp(advice.recommendedDeadzone, 0.0, MaximumRecommendedDeadzone);
        if (result.innerDeadzone + result.outerDeadzone >= 0.98)
        {
            result.outerDeadzone =
                std::max(0.0, 0.97 - result.innerDeadzone);
        }
        return result.Valid() ? result : calibration;
    }

private:
    static constexpr std::size_t MinimumEvidence = 32;
    static constexpr double MaximumNeutralObservation = 0.35;
    static constexpr double MaximumRecommendedDeadzone = 0.3;
    static constexpr double ChangeThreshold = 0.015;

    std::array<double, Capacity> samples_{};
    std::size_t count_ = 0;
    std::size_t cursor_ = 0;
};
} // namespace latebrake::accessibility
