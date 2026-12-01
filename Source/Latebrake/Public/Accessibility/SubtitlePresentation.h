#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace latebrake::accessibility
{
enum class CaptionSpeaker : std::uint8_t
{
    System,
    RaceEngineer,
    Vehicle,
    Environment,
};

struct CaptionStyle final
{
    double textScale = 1.0;
    double backgroundOpacity = 0.82;
    double maxWidthFraction = 0.72;
    int maxLines = 3;
    bool speakerLabels = true;
    bool soundDescriptions = true;

    bool Valid() const noexcept
    {
        return std::isfinite(textScale) &&
               textScale >= 0.8 && textScale <= 2.0 &&
               std::isfinite(backgroundOpacity) &&
               backgroundOpacity >= 0.35 && backgroundOpacity <= 1.0 &&
               std::isfinite(maxWidthFraction) &&
               maxWidthFraction >= 0.4 && maxWidthFraction <= 0.95 &&
               maxLines >= 1 && maxLines <= 6;
    }
};

struct CaptionEvent final
{
    CaptionSpeaker speaker = CaptionSpeaker::System;
    std::string_view text{};
    double startSeconds = 0.0;
    double durationSeconds = 2.0;
    std::uint64_t dedupeKey = 0;
    bool soundDescription = false;
    bool urgent = false;

    bool Valid() const noexcept
    {
        return !text.empty() &&
               text.size() <= 240 &&
               std::isfinite(startSeconds) && startSeconds >= 0.0 &&
               std::isfinite(durationSeconds) &&
               durationSeconds >= 0.5 && durationSeconds <= 12.0;
    }
};

struct CaptionLayout final
{
    double x = 0.0;
    double y = 0.0;
    double width = 0.0;
    double lineHeight = 0.0;
    int estimatedLines = 0;
    bool valid = false;
};

inline CaptionLayout ResolveCaptionLayout(
    const CaptionStyle& style,
    double viewportWidth,
    double viewportHeight,
    double safeInsetPixels,
    std::size_t characterCount) noexcept
{
    CaptionLayout result;
    if (!style.Valid() ||
        !std::isfinite(viewportWidth) ||
        !std::isfinite(viewportHeight) ||
        !std::isfinite(safeInsetPixels) ||
        viewportWidth < 320.0 ||
        viewportHeight < 240.0 ||
        safeInsetPixels < 0.0 ||
        safeInsetPixels * 2.0 >= std::min(viewportWidth, viewportHeight))
    {
        return result;
    }
    const double usableWidth = viewportWidth - 2.0 * safeInsetPixels;
    result.width = std::min(
        usableWidth,
        viewportWidth * style.maxWidthFraction);
    result.lineHeight = 28.0 * style.textScale;
    const double approximateGlyphWidth = 14.0 * style.textScale;
    const auto perLine = std::max<std::size_t>(
        1,
        static_cast<std::size_t>(result.width / approximateGlyphWidth));
    result.estimatedLines = static_cast<int>(
        std::max<std::size_t>(
            1, (characterCount + perLine - 1) / perLine));
    result.estimatedLines =
        std::min(result.estimatedLines, style.maxLines);
    const double blockHeight =
        result.lineHeight * static_cast<double>(result.estimatedLines) +
        24.0 * style.textScale;
    result.x = (viewportWidth - result.width) * 0.5;
    result.y = std::max(
        safeInsetPixels,
        viewportHeight - safeInsetPixels - blockHeight - 72.0);
    result.valid =
        result.x >= 0.0 &&
        result.y >= 0.0 &&
        result.x + result.width <= viewportWidth + 1e-9 &&
        result.y + blockHeight <= viewportHeight + 1e-9;
    return result;
}

class CaptionTimeline final
{
public:
    static constexpr std::size_t Capacity = 24;

    void Reset() noexcept
    {
        values_ = {};
        count_ = 0;
        dropped_ = 0;
    }

    bool Push(CaptionEvent event) noexcept
    {
        if (!event.Valid())
        {
            return false;
        }
        if (event.dedupeKey != 0)
        {
            for (std::size_t i = 0; i < count_; ++i)
            {
                const auto& existing = values_[i];
                if (existing.dedupeKey == event.dedupeKey &&
                    std::abs(existing.startSeconds - event.startSeconds) < 0.4)
                {
                    return false;
                }
            }
        }
        if (count_ < Capacity)
        {
            values_[count_++] = event;
            return true;
        }
        std::size_t replace = Capacity;
        for (std::size_t i = 0; i < count_; ++i)
        {
            if (!values_[i].urgent)
            {
                replace = i;
                break;
            }
        }
        if (replace == Capacity && !event.urgent)
        {
            ++dropped_;
            return false;
        }
        if (replace == Capacity)
        {
            replace = 0;
        }
        for (std::size_t i = replace + 1; i < count_; ++i)
        {
            values_[i - 1] = values_[i];
        }
        values_[count_ - 1] = event;
        ++dropped_;
        return true;
    }

    std::size_t Active(
        double nowSeconds,
        std::array<CaptionEvent, Capacity>& output) const noexcept
    {
        output = {};
        if (!std::isfinite(nowSeconds) || nowSeconds < 0.0)
        {
            return 0;
        }
        std::size_t count = 0;
        for (std::size_t i = 0; i < count_; ++i)
        {
            const auto& event = values_[i];
            if (nowSeconds >= event.startSeconds &&
                nowSeconds <= event.startSeconds + event.durationSeconds)
            {
                output[count++] = event;
            }
        }
        return count;
    }

    void Prune(double nowSeconds) noexcept
    {
        if (!std::isfinite(nowSeconds) || nowSeconds < 0.0)
        {
            return;
        }
        std::size_t write = 0;
        for (std::size_t read = 0; read < count_; ++read)
        {
            const auto& event = values_[read];
            if (event.startSeconds + event.durationSeconds >= nowSeconds)
            {
                values_[write++] = event;
            }
        }
        while (write < count_)
        {
            values_[write++] = {};
        }
        count_ = 0;
        while (count_ < Capacity && values_[count_].Valid())
        {
            ++count_;
        }
    }

    std::size_t Size() const noexcept { return count_; }
    std::uint64_t Dropped() const noexcept { return dropped_; }

private:
    std::array<CaptionEvent, Capacity> values_{};
    std::size_t count_ = 0;
    std::uint64_t dropped_ = 0;
};
} // namespace latebrake::accessibility
