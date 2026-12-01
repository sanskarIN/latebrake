#pragma once

#include "Accessibility/ControlTypes.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::accessibility
{
struct ControlUsageEvent final
{
    ControlAction action = ControlAction::None;
    InputDeviceKind device = InputDeviceKind::Unknown;
    double timestampSeconds = 0.0;
    double magnitude = 0.0;
    bool activated = false;

    bool Valid() const noexcept
    {
        return action != ControlAction::None &&
               action != ControlAction::Count &&
               device != InputDeviceKind::Unknown &&
               std::isfinite(timestampSeconds) &&
               timestampSeconds >= 0.0 &&
               std::isfinite(magnitude) &&
               magnitude >= 0.0 &&
               magnitude <= 1.0;
    }
};

struct ActionUsageSummary final
{
    std::uint64_t samples = 0;
    std::uint64_t activations = 0;
    double meanMagnitude = 0.0;
    double peakMagnitude = 0.0;
};

struct ControlUsageSummary final
{
    std::array<ActionUsageSummary,
        static_cast<std::size_t>(ControlAction::Count)> actions{};
    std::array<std::uint64_t, 5> deviceSamples{};
    std::uint64_t totalEvents = 0;
    double durationSeconds = 0.0;
};

class ControlUsageJournal final
{
public:
    static constexpr std::size_t Capacity = 512;

    void Reset() noexcept
    {
        events_ = {};
        count_ = 0;
        cursor_ = 0;
        totalRecorded_ = 0;
        lastTimestampSeconds_ = 0.0;
        hasTimestamp_ = false;
    }

    bool Record(ControlUsageEvent event) noexcept
    {
        if (!event.Valid() ||
            (hasTimestamp_ && event.timestampSeconds < lastTimestampSeconds_))
        {
            return false;
        }
        events_[cursor_] = event;
        cursor_ = (cursor_ + 1) % events_.size();
        if (count_ < events_.size())
        {
            ++count_;
        }
        ++totalRecorded_;
        lastTimestampSeconds_ = event.timestampSeconds;
        hasTimestamp_ = true;
        return true;
    }

    std::size_t Size() const noexcept { return count_; }
    std::uint64_t TotalRecorded() const noexcept { return totalRecorded_; }

    const ControlUsageEvent* AtOldest(std::size_t index) const noexcept
    {
        if (index >= count_)
        {
            return nullptr;
        }
        const std::size_t start =
            count_ == Capacity ? cursor_ : 0;
        return &events_[(start + index) % Capacity];
    }

    ControlUsageSummary Summary() const noexcept
    {
        ControlUsageSummary result;
        result.totalEvents = count_;
        if (count_ == 0)
        {
            return result;
        }

        std::array<double,
            static_cast<std::size_t>(ControlAction::Count)> magnitudeSums{};
        const auto* first = AtOldest(0);
        const auto* last = AtOldest(count_ - 1);
        if (first && last)
        {
            result.durationSeconds =
                last->timestampSeconds - first->timestampSeconds;
        }

        for (std::size_t i = 0; i < count_; ++i)
        {
            const auto* event = AtOldest(i);
            if (!event)
            {
                continue;
            }
            const auto actionIndex =
                static_cast<std::size_t>(event->action);
            auto& action = result.actions[actionIndex];
            ++action.samples;
            action.activations += event->activated ? 1u : 0u;
            magnitudeSums[actionIndex] += event->magnitude;
            action.peakMagnitude =
                std::max(action.peakMagnitude, event->magnitude);

            const auto deviceIndex =
                static_cast<std::size_t>(event->device);
            if (deviceIndex < result.deviceSamples.size())
            {
                ++result.deviceSamples[deviceIndex];
            }
        }

        for (std::size_t i = 0; i < result.actions.size(); ++i)
        {
            if (result.actions[i].samples > 0)
            {
                result.actions[i].meanMagnitude =
                    magnitudeSums[i] /
                    static_cast<double>(result.actions[i].samples);
            }
        }
        return result;
    }

private:
    std::array<ControlUsageEvent, Capacity> events_{};
    std::size_t count_ = 0;
    std::size_t cursor_ = 0;
    std::uint64_t totalRecorded_ = 0;
    double lastTimestampSeconds_ = 0.0;
    bool hasTimestamp_ = false;
};
} // namespace latebrake::accessibility
