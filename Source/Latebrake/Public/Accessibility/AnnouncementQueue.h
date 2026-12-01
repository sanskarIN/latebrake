#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace latebrake::accessibility
{
enum class AnnouncementPriority : std::uint8_t
{
    Info,
    Important,
    Critical,
};

struct AccessibilityAnnouncement final
{
    std::string_view text{};
    AnnouncementPriority priority = AnnouncementPriority::Info;
    double timestampSeconds = 0.0;
    double minimumVisibleSeconds = 1.5;
    std::uint32_t dedupeKey = 0;

    bool Valid() const noexcept
    {
        return !text.empty() &&
               text.size() <= 160 &&
               std::isfinite(timestampSeconds) &&
               timestampSeconds >= 0.0 &&
               std::isfinite(minimumVisibleSeconds) &&
               minimumVisibleSeconds >= 0.5 &&
               minimumVisibleSeconds <= 10.0;
    }
};

class AccessibilityAnnouncementQueue final
{
public:
    static constexpr std::size_t Capacity = 16;

    void Reset() noexcept
    {
        values_ = {};
        count_ = 0;
    }

    bool Push(AccessibilityAnnouncement announcement) noexcept
    {
        if (!announcement.Valid())
        {
            return false;
        }
        if (announcement.dedupeKey != 0)
        {
            for (std::size_t i = 0; i < count_; ++i)
            {
                if (values_[i].dedupeKey == announcement.dedupeKey &&
                    announcement.timestampSeconds - values_[i].timestampSeconds <
                        DedupeWindowSeconds)
                {
                    if (static_cast<unsigned>(announcement.priority) >
                        static_cast<unsigned>(values_[i].priority))
                    {
                        values_[i] = announcement;
                        Sort();
                        return true;
                    }
                    return false;
                }
            }
        }

        if (count_ < values_.size())
        {
            values_[count_++] = announcement;
        }
        else
        {
            std::size_t replace = count_;
            for (std::size_t i = 0; i < count_; ++i)
            {
                if (static_cast<unsigned>(values_[i].priority) <
                    static_cast<unsigned>(announcement.priority))
                {
                    replace = i;
                    break;
                }
            }
            if (replace == count_)
            {
                return false;
            }
            values_[replace] = announcement;
        }
        Sort();
        return true;
    }

    const AccessibilityAnnouncement* Front() const noexcept
    {
        return count_ > 0 ? &values_[0] : nullptr;
    }

    bool Dismiss(double nowSeconds, bool force = false) noexcept
    {
        if (count_ == 0 ||
            !std::isfinite(nowSeconds) ||
            nowSeconds < values_[0].timestampSeconds)
        {
            return false;
        }
        if (!force &&
            nowSeconds - values_[0].timestampSeconds <
                values_[0].minimumVisibleSeconds)
        {
            return false;
        }
        for (std::size_t i = 1; i < count_; ++i)
        {
            values_[i - 1] = values_[i];
        }
        --count_;
        values_[count_] = {};
        return true;
    }

    std::size_t Size() const noexcept { return count_; }

private:
    void Sort() noexcept
    {
        for (std::size_t i = 1; i < count_; ++i)
        {
            auto value = values_[i];
            std::size_t j = i;
            while (j > 0)
            {
                const auto& prior = values_[j - 1];
                const bool higherPriority =
                    static_cast<unsigned>(value.priority) >
                    static_cast<unsigned>(prior.priority);
                const bool samePriorityEarlier =
                    value.priority == prior.priority &&
                    value.timestampSeconds < prior.timestampSeconds;
                if (!higherPriority && !samePriorityEarlier)
                {
                    break;
                }
                values_[j] = prior;
                --j;
            }
            values_[j] = value;
        }
    }

    static constexpr double DedupeWindowSeconds = 2.0;
    std::array<AccessibilityAnnouncement, Capacity> values_{};
    std::size_t count_ = 0;
};
} // namespace latebrake::accessibility
