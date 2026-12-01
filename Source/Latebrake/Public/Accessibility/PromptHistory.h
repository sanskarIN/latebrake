#pragma once

#include "Accessibility/ControlTypes.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::accessibility
{
struct PromptObservation final
{
    ControlAction action = ControlAction::None;
    InputDeviceKind device = InputDeviceKind::Unknown;
    double timestampSeconds = 0.0;
    bool shown = false;
    bool activated = false;

    bool Valid() const noexcept
    {
        return action != ControlAction::None &&
               device != InputDeviceKind::Unknown &&
               std::isfinite(timestampSeconds) &&
               timestampSeconds >= 0.0 &&
               (!activated || shown);
    }
};

struct PromptUsageSummary final
{
    std::uint64_t shown = 0;
    std::uint64_t activated = 0;
    double activationRate = 0.0;
    double lastShownSeconds = 0.0;
    bool valid = false;
};

class PromptHistory final
{
public:
    static constexpr std::size_t Capacity = 128;

    void Reset() noexcept
    {
        values_ = {};
        start_ = 0;
        count_ = 0;
        total_ = 0;
    }

    bool Record(PromptObservation observation) noexcept
    {
        if (!observation.Valid())
        {
            return false;
        }
        if (count_ > 0)
        {
            const auto& last =
                values_[(start_ + count_ - 1) % Capacity];
            if (observation.timestampSeconds < last.timestampSeconds)
            {
                return false;
            }
        }
        if (count_ < Capacity)
        {
            values_[(start_ + count_) % Capacity] = observation;
            ++count_;
        }
        else
        {
            values_[start_] = observation;
            start_ = (start_ + 1) % Capacity;
        }
        ++total_;
        return true;
    }

    PromptUsageSummary Summarize(ControlAction action) const noexcept
    {
        PromptUsageSummary out;
        if (action == ControlAction::None)
        {
            return out;
        }
        for (std::size_t i = 0; i < count_; ++i)
        {
            const auto& value =
                values_[(start_ + i) % Capacity];
            if (value.action != action)
            {
                continue;
            }
            out.shown += value.shown ? 1u : 0u;
            out.activated += value.activated ? 1u : 0u;
            if (value.shown)
            {
                out.lastShownSeconds =
                    std::max(out.lastShownSeconds,
                             value.timestampSeconds);
            }
        }
        out.activationRate = out.shown > 0
            ? static_cast<double>(out.activated) /
              static_cast<double>(out.shown)
            : 0.0;
        out.valid = true;
        return out;
    }

    std::size_t Size() const noexcept { return count_; }
    std::uint64_t Total() const noexcept { return total_; }

private:
    std::array<PromptObservation, Capacity> values_{};
    std::size_t start_ = 0;
    std::size_t count_ = 0;
    std::uint64_t total_ = 0;
};
} // namespace latebrake::accessibility
