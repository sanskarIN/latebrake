#pragma once

#include "Accessibility/ColorContrast.h"
#include "Accessibility/VisualCuePolicy.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace latebrake::accessibility
{
struct RaceAccessibilityState final
{
    double raceSeconds = 0.0;
    int lap = 0;
    int totalLaps = 0;
    int gate = 0;
    int totalGates = 0;
    double speedKph = 0.0;
    bool raceActive = false;
    bool paused = false;
    bool wrongWay = false;
    bool offTrack = false;
    bool brakeRisk = false;
    bool collisionRisk = false;
    bool fuelLow = false;
    bool damaged = false;
    bool finished = false;
    bool newRecord = false;
    bool inputConnected = true;

    bool Valid() const noexcept
    {
        return std::isfinite(raceSeconds) && raceSeconds >= 0.0 &&
               lap >= 0 && totalLaps >= 0 && lap <= totalLaps &&
               gate >= 0 && totalGates >= 0 && gate <= totalGates &&
               std::isfinite(speedKph) && speedKph >= 0.0 &&
               speedKph <= 1000.0;
    }
};

struct AccessibleStatusItem final
{
    std::string_view text{};
    SemanticColorRole role = SemanticColorRole::Neutral;
    CueSeverity severity = CueSeverity::Informational;
    std::uint64_t key = 0;
    bool safetyRelevant = false;

    bool Valid() const noexcept
    {
        return !text.empty() && key != 0;
    }
};

struct RaceAccessibilitySnapshot final
{
    static constexpr std::size_t Capacity = 12;
    std::array<AccessibleStatusItem, Capacity> items{};
    std::size_t count = 0;
    bool valid = false;

    bool Add(AccessibleStatusItem item) noexcept
    {
        if (!item.Valid() || count >= Capacity)
        {
            return false;
        }
        items[count++] = item;
        return true;
    }
};

inline RaceAccessibilitySnapshot BuildRaceAccessibilitySnapshot(
    const RaceAccessibilityState& state) noexcept
{
    RaceAccessibilitySnapshot out;
    if (!state.Valid())
    {
        return out;
    }
    if (!state.inputConnected)
    {
        out.Add({"Controller disconnected", SemanticColorRole::Critical,
                 CueSeverity::Critical, 0x2001, true});
    }
    if (state.wrongWay)
    {
        out.Add({"Wrong way", SemanticColorRole::Critical,
                 CueSeverity::Critical, 0x2002, true});
    }
    if (state.collisionRisk)
    {
        out.Add({"Car close", SemanticColorRole::Critical,
                 CueSeverity::Critical, 0x2003, true});
    }
    if (state.brakeRisk)
    {
        out.Add({"Brake", SemanticColorRole::Critical,
                 CueSeverity::Critical, 0x2004, true});
    }
    if (state.offTrack)
    {
        out.Add({"Off track", SemanticColorRole::Caution,
                 CueSeverity::Warning, 0x2005, true});
    }
    if (state.fuelLow)
    {
        out.Add({"Fuel low", SemanticColorRole::Caution,
                 CueSeverity::Warning, 0x2006, false});
    }
    if (state.damaged)
    {
        out.Add({"Vehicle damage", SemanticColorRole::Caution,
                 CueSeverity::Warning, 0x2007, false});
    }
    if (state.finished)
    {
        out.Add({"Finished", SemanticColorRole::Positive,
                 CueSeverity::Advisory, 0x2008, false});
    }
    if (state.newRecord)
    {
        out.Add({"New best", SemanticColorRole::Positive,
                 CueSeverity::Advisory, 0x2009, false});
    }
    if (state.paused)
    {
        out.Add({"Paused", SemanticColorRole::Informational,
                 CueSeverity::Informational, 0x2010, false});
    }
    out.valid = true;
    return out;
}

inline bool SnapshotSafetyFirst(
    const RaceAccessibilitySnapshot& snapshot) noexcept
{
    if (!snapshot.valid)
    {
        return false;
    }
    bool leftSafety = false;
    for (std::size_t i = 0; i < snapshot.count; ++i)
    {
        const auto& item = snapshot.items[i];
        if (!item.Valid())
        {
            return false;
        }
        if (!item.safetyRelevant)
        {
            leftSafety = true;
        }
        else if (leftSafety)
        {
            return false;
        }
    }
    return true;
}
} // namespace latebrake::accessibility
