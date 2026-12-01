#pragma once

#include "Accessibility/ControlTypes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace latebrake::accessibility
{
struct LatencySample final
{
    double inputTimestampSeconds = 0.0;
    double appliedTimestampSeconds = 0.0;

    bool Valid() const noexcept
    {
        return std::isfinite(inputTimestampSeconds) &&
               std::isfinite(appliedTimestampSeconds) &&
               inputTimestampSeconds >= 0.0 &&
               appliedTimestampSeconds >= inputTimestampSeconds &&
               appliedTimestampSeconds - inputTimestampSeconds <= 1.0;
    }

    double Seconds() const noexcept
    {
        return Valid()
            ? appliedTimestampSeconds - inputTimestampSeconds
            : 0.0;
    }
};

struct LatencySummary final
{
    std::size_t samples = 0;
    double minimumMilliseconds = 0.0;
    double maximumMilliseconds = 0.0;
    double meanMilliseconds = 0.0;
    double p95Milliseconds = 0.0;
    bool enoughEvidence = false;
};

class InputLatencyTracker final
{
public:
    static constexpr std::size_t Capacity = 120;

    void Reset() noexcept
    {
        values_ = {};
        count_ = 0;
        cursor_ = 0;
    }

    bool Observe(LatencySample sample) noexcept
    {
        if (!sample.Valid())
        {
            return false;
        }
        values_[cursor_] = sample.Seconds() * 1000.0;
        cursor_ = (cursor_ + 1) % values_.size();
        if (count_ < values_.size())
        {
            ++count_;
        }
        return true;
    }

    LatencySummary Summary() const noexcept
    {
        LatencySummary result;
        result.samples = count_;
        if (count_ == 0)
        {
            return result;
        }
        std::array<double, Capacity> sorted{};
        double sum = 0.0;
        result.minimumMilliseconds = values_[0];
        result.maximumMilliseconds = values_[0];
        for (std::size_t i = 0; i < count_; ++i)
        {
            const double value = values_[i];
            sorted[i] = value;
            sum += value;
            result.minimumMilliseconds =
                std::min(result.minimumMilliseconds, value);
            result.maximumMilliseconds =
                std::max(result.maximumMilliseconds, value);
        }
        std::sort(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(count_));
        result.meanMilliseconds = sum / static_cast<double>(count_);
        const std::size_t p95Index =
            std::min(count_ - 1,
                     static_cast<std::size_t>(
                         std::ceil(static_cast<double>(count_) * 0.95) - 1.0));
        result.p95Milliseconds = sorted[p95Index];
        result.enoughEvidence = count_ >= 30;
        return result;
    }

private:
    std::array<double, Capacity> values_{};
    std::size_t count_ = 0;
    std::size_t cursor_ = 0;
};
} // namespace latebrake::accessibility
