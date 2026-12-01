#pragma once

#include "Accessibility/ColorContrast.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace latebrake::accessibility
{
enum class CueSeverity : std::uint8_t
{
    Informational,
    Advisory,
    Warning,
    Critical,
};

enum class CueKind : std::uint8_t
{
    None,
    RaceStart,
    WrongWay,
    OffTrack,
    BrakeRisk,
    CollisionRisk,
    FuelLow,
    Damage,
    Finish,
    Record,
    MenuConfirmation,
    InputDisconnected,
};

struct CuePreferences final
{
    bool text = true;
    bool icon = true;
    bool color = true;
    bool haptic = true;
    bool audioCaption = true;
    bool requireRedundancy = true;

    bool Valid() const noexcept
    {
        return text || icon || color || haptic || audioCaption;
    }
};

struct SemanticCue final
{
    CueKind kind = CueKind::None;
    CueSeverity severity = CueSeverity::Informational;
    SemanticColorRole colorRole = SemanticColorRole::Neutral;
    std::string_view text{};
    std::string_view icon{};
    double minimumVisibleSeconds = 1.0;
    std::uint64_t dedupeKey = 0;
    bool safetyRelevant = false;

    bool Valid() const noexcept
    {
        return kind != CueKind::None &&
               !text.empty() &&
               std::isfinite(minimumVisibleSeconds) &&
               minimumVisibleSeconds >= 0.25 &&
               minimumVisibleSeconds <= 15.0;
    }
};

inline SemanticCue DescribeCue(CueKind kind) noexcept
{
    switch (kind)
    {
        case CueKind::RaceStart:
            return {kind, CueSeverity::Advisory,
                    SemanticColorRole::Positive, "GO", "start",
                    0.75, 0x1001, true};
        case CueKind::WrongWay:
            return {kind, CueSeverity::Critical,
                    SemanticColorRole::Critical, "Wrong way", "direction",
                    1.5, 0x1002, true};
        case CueKind::OffTrack:
            return {kind, CueSeverity::Warning,
                    SemanticColorRole::Caution, "Off track", "road",
                    1.0, 0x1003, true};
        case CueKind::BrakeRisk:
            return {kind, CueSeverity::Critical,
                    SemanticColorRole::Critical, "Brake", "brake",
                    0.75, 0x1004, true};
        case CueKind::CollisionRisk:
            return {kind, CueSeverity::Critical,
                    SemanticColorRole::Critical, "Car close", "proximity",
                    0.75, 0x1005, true};
        case CueKind::FuelLow:
            return {kind, CueSeverity::Warning,
                    SemanticColorRole::Caution, "Fuel low", "fuel",
                    2.0, 0x1006, false};
        case CueKind::Damage:
            return {kind, CueSeverity::Warning,
                    SemanticColorRole::Caution, "Vehicle damage", "damage",
                    2.0, 0x1007, false};
        case CueKind::Finish:
            return {kind, CueSeverity::Advisory,
                    SemanticColorRole::Positive, "Finished", "finish",
                    2.5, 0x1008, false};
        case CueKind::Record:
            return {kind, CueSeverity::Advisory,
                    SemanticColorRole::Positive, "New best", "record",
                    2.5, 0x1009, false};
        case CueKind::MenuConfirmation:
            return {kind, CueSeverity::Informational,
                    SemanticColorRole::Informational, "Confirmed", "check",
                    0.8, 0x1010, false};
        case CueKind::InputDisconnected:
            return {kind, CueSeverity::Critical,
                    SemanticColorRole::Critical, "Controller disconnected",
                    "input", 2.0, 0x1011, true};
        default:
            return {};
    }
}

struct CueRoute final
{
    bool showText = false;
    bool showIcon = false;
    bool showColor = false;
    bool requestHaptic = false;
    bool createCaption = false;
    int activeChannels = 0;
    bool valid = false;
};

inline CueRoute RouteCue(
    const SemanticCue& cue,
    const CuePreferences& preferences,
    bool hapticsAvailable,
    bool captionsAvailable) noexcept
{
    CueRoute result;
    if (!cue.Valid() || !preferences.Valid())
    {
        return result;
    }
    result.showText = preferences.text;
    result.showIcon = preferences.icon;
    result.showColor = preferences.color;
    result.requestHaptic = preferences.haptic && hapticsAvailable;
    result.createCaption =
        preferences.audioCaption && captionsAvailable;
    result.activeChannels =
        static_cast<int>(result.showText) +
        static_cast<int>(result.showIcon) +
        static_cast<int>(result.showColor) +
        static_cast<int>(result.requestHaptic) +
        static_cast<int>(result.createCaption);

    // Safety-relevant state should not become color-only or haptic-only.
    if (cue.safetyRelevant &&
        !result.showText &&
        !result.showIcon)
    {
        result.showText = true;
        ++result.activeChannels;
    }
    if (preferences.requireRedundancy &&
        cue.safetyRelevant &&
        result.activeChannels < 2)
    {
        if (!result.showIcon)
        {
            result.showIcon = true;
            ++result.activeChannels;
        }
        if (result.activeChannels < 2 && !result.showText)
        {
            result.showText = true;
            ++result.activeChannels;
        }
    }
    result.valid = result.activeChannels > 0;
    return result;
}
} // namespace latebrake::accessibility
