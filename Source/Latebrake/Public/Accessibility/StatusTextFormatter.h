#pragma once

#include "Accessibility/RaceAccessibilitySnapshot.h"

#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace latebrake::accessibility
{
struct StatusText final
{
    std::string primary{};
    std::string secondary{};
    bool valid = false;
};

inline std::string BoundedIntegerText(
    int value,
    int minimum,
    int maximum) noexcept
{
    if (value < minimum || value > maximum)
    {
        return {};
    }
    std::array<char, 24> buffer{};
    const auto [ptr, error] =
        std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    if (error != std::errc{})
    {
        return {};
    }
    return std::string(buffer.data(), ptr);
}

inline StatusText FormatLapStatus(
    int lap,
    int totalLaps) noexcept
{
    StatusText out;
    if (lap < 0 || totalLaps <= 0 || lap > totalLaps ||
        totalLaps > 9999)
    {
        return out;
    }
    out.primary = "Lap " + BoundedIntegerText(lap, 0, 9999) +
                  " of " + BoundedIntegerText(totalLaps, 1, 9999);
    out.valid = true;
    return out;
}

inline StatusText FormatGateStatus(
    int gate,
    int totalGates) noexcept
{
    StatusText out;
    if (gate < 0 || totalGates <= 0 || gate > totalGates ||
        totalGates > 9999)
    {
        return out;
    }
    out.primary = "Gate " + BoundedIntegerText(gate, 0, 9999) +
                  " of " + BoundedIntegerText(totalGates, 1, 9999);
    out.valid = true;
    return out;
}

inline StatusText HighestPriorityStatusText(
    const RaceAccessibilitySnapshot& snapshot) noexcept
{
    StatusText out;
    if (!snapshot.valid)
    {
        return out;
    }
    const AccessibleStatusItem* best = nullptr;
    for (std::size_t i = 0; i < snapshot.count; ++i)
    {
        const auto& item = snapshot.items[i];
        if (!item.Valid())
        {
            return {};
        }
        if (!best ||
            static_cast<unsigned>(item.severity) >
            static_cast<unsigned>(best->severity))
        {
            best = &item;
        }
    }
    if (best)
    {
        out.primary.assign(best->text);
        out.valid = true;
    }
    return out;
}
} // namespace latebrake::accessibility
