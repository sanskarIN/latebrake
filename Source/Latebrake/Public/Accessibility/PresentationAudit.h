#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::accessibility
{
enum class PresentationAuditKind : std::uint8_t
{
    CueShown,
    CueSuppressed,
    CaptionShown,
    CaptionDropped,
    FocusMoved,
    FocusFallback,
    ContrastFallback,
    FlashLimited,
    PromptShown,
    InvalidFrame,
};

struct PresentationAuditEvent final
{
    PresentationAuditKind kind = PresentationAuditKind::InvalidFrame;
    double timestampSeconds = 0.0;
    std::uint64_t subject = 0;
    std::uint32_t detail = 0;

    bool Valid() const noexcept
    {
        return std::isfinite(timestampSeconds) &&
               timestampSeconds >= 0.0;
    }
};

class PresentationAudit final
{
public:
    static constexpr std::size_t Capacity = 256;

    void Reset() noexcept
    {
        values_ = {};
        count_ = 0;
        total_ = 0;
        dropped_ = 0;
    }

    bool Record(PresentationAuditEvent event) noexcept
    {
        if (!event.Valid())
        {
            return false;
        }
        if (count_ > 0)
        {
            const auto& last = values_[(start_ + count_ - 1) % Capacity];
            if (event.timestampSeconds < last.timestampSeconds)
            {
                return false;
            }
        }
        if (count_ < Capacity)
        {
            values_[(start_ + count_) % Capacity] = event;
            ++count_;
        }
        else
        {
            values_[start_] = event;
            start_ = (start_ + 1) % Capacity;
            ++dropped_;
        }
        ++total_;
        return true;
    }

    const PresentationAuditEvent* At(std::size_t index) const noexcept
    {
        return index < count_
            ? &values_[(start_ + index) % Capacity]
            : nullptr;
    }

    std::uint64_t Count(PresentationAuditKind kind) const noexcept
    {
        std::uint64_t count = 0;
        for (std::size_t i = 0; i < count_; ++i)
        {
            const auto* event = At(i);
            if (event && event->kind == kind)
            {
                ++count;
            }
        }
        return count;
    }

    std::size_t Size() const noexcept { return count_; }
    std::uint64_t Total() const noexcept { return total_; }
    std::uint64_t Dropped() const noexcept { return dropped_; }

private:
    std::array<PresentationAuditEvent, Capacity> values_{};
    std::size_t start_ = 0;
    std::size_t count_ = 0;
    std::uint64_t total_ = 0;
    std::uint64_t dropped_ = 0;
};
} // namespace latebrake::accessibility
