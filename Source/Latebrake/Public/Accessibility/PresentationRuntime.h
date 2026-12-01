#pragma once

#include "Accessibility/ActionPromptPresentation.h"
#include "Accessibility/AnnouncementQueue.h"
#include "Accessibility/ColorContrast.h"
#include "Accessibility/FlashSafetyLimiter.h"
#include "Accessibility/HudAccessibilityLayout.h"
#include "Accessibility/MenuFocusGraph.h"
#include "Accessibility/PresentationAudit.h"
#include "Accessibility/RaceAccessibilitySnapshot.h"
#include "Accessibility/SubtitlePresentation.h"
#include "Accessibility/VisualCuePolicy.h"

#include <cmath>
#include <cstdint>
#include <limits>

namespace latebrake::accessibility
{
struct PresentationPreferences final
{
    SemanticPalette palette{};
    CuePreferences cues{};
    CaptionStyle captions{};
    FlashPreferences flash{};
    ReadabilityPreferences readability{};
    bool captionsEnabled = true;
    bool promptsEnabled = true;
    bool announcementsEnabled = true;

    bool Valid() const noexcept
    {
        return palette.Valid() &&
               cues.Valid() &&
               captions.Valid() &&
               flash.Valid() &&
               ResolveReadability(readability).valid;
    }
};

struct PresentationFrameInput final
{
    double timestampSeconds = 0.0;
    double viewportWidth = 0.0;
    double viewportHeight = 0.0;
    double dpiScale = 1.0;
    double safeInsetPixels = 0.0;
    RaceAccessibilityState race{};
    double requestedFlashLuminance = 0.0;
    bool hapticsAvailable = false;

    bool Valid() const noexcept
    {
        return std::isfinite(timestampSeconds) &&
               timestampSeconds >= 0.0 &&
               std::isfinite(viewportWidth) &&
               viewportWidth >= 640.0 &&
               std::isfinite(viewportHeight) &&
               viewportHeight >= 360.0 &&
               std::isfinite(dpiScale) &&
               dpiScale > 0.0 && dpiScale <= 8.0 &&
               std::isfinite(safeInsetPixels) &&
               safeInsetPixels >= 0.0 &&
               std::isfinite(requestedFlashLuminance) &&
               requestedFlashLuminance >= 0.0 &&
               requestedFlashLuminance <= 1.0 &&
               race.Valid();
    }
};

inline std::uint32_t AnnouncementDedupeKey(std::uint64_t key) noexcept
{
    if (key == 0 ||
        key > static_cast<std::uint64_t>(
            std::numeric_limits<std::uint32_t>::max()))
    {
        return 0;
    }
    return static_cast<std::uint32_t>(key);
}

struct PresentationFrameOutput final
{
    RaceAccessibilitySnapshot snapshot{};
    HudAccessibilityPlan layout{};
    FlashDecision flash{};
    bool paletteContrastQualified = false;
    int routedSafetyCues = 0;
    bool valid = false;
};

class AccessibilityPresentationRuntime final
{
public:
    bool Initialize(
        PresentationPreferences preferences,
        double nowSeconds) noexcept
    {
        if (!preferences.Valid() ||
            !std::isfinite(nowSeconds) ||
            nowSeconds < 0.0)
        {
            return false;
        }
        preferences_ = preferences;
        captions_.Reset();
        announcements_.Reset();
        audit_.Reset();
        flash_.Reset();
        initialized_ = true;
        lastTimestamp_ = nowSeconds;
        return true;
    }

    bool ApplyPreferences(
        PresentationPreferences preferences,
        double nowSeconds) noexcept
    {
        if (!initialized_ ||
            !preferences.Valid() ||
            !std::isfinite(nowSeconds) ||
            nowSeconds < lastTimestamp_)
        {
            return false;
        }
        preferences_ = preferences;
        lastTimestamp_ = nowSeconds;
        return true;
    }

    PresentationFrameOutput Resolve(
        const PresentationFrameInput& input) noexcept
    {
        PresentationFrameOutput out;
        if (!initialized_ ||
            !input.Valid() ||
            input.timestampSeconds < lastTimestamp_)
        {
            audit_.Record({
                PresentationAuditKind::InvalidFrame,
                std::isfinite(input.timestampSeconds) &&
                input.timestampSeconds >= lastTimestamp_
                    ? input.timestampSeconds
                    : lastTimestamp_,
                0, 0});
            return out;
        }
        lastTimestamp_ = input.timestampSeconds;
        out.snapshot = BuildRaceAccessibilitySnapshot(input.race);
        out.layout = BuildHudAccessibilityPlan(
            preferences_.readability,
            input.viewportWidth,
            input.viewportHeight,
            input.dpiScale,
            preferences_.captionsEnabled,
            preferences_.promptsEnabled);
        out.flash = flash_.Apply(
            preferences_.flash,
            {input.timestampSeconds, input.requestedFlashLuminance});
        out.paletteContrastQualified =
            PaletteHasRedundantContrast(preferences_.palette);

        if (!out.snapshot.valid || !out.layout.valid || !out.flash.valid)
        {
            return out;
        }

        for (std::size_t i = 0; i < out.snapshot.count; ++i)
        {
            const auto& item = out.snapshot.items[i];
            if (!item.safetyRelevant)
            {
                continue;
            }
            SemanticCue cue;
            cue.kind = CueKind::CollisionRisk;
            cue.severity = item.severity;
            cue.colorRole = item.role;
            cue.text = item.text;
            cue.icon = "status";
            cue.minimumVisibleSeconds = 0.75;
            cue.dedupeKey = item.key;
            cue.safetyRelevant = true;
            const auto route = RouteCue(
                cue, preferences_.cues,
                input.hapticsAvailable,
                preferences_.captionsEnabled);
            if (route.valid)
            {
                ++out.routedSafetyCues;
                audit_.Record({
                    PresentationAuditKind::CueShown,
                    input.timestampSeconds,
                    item.key,
                    static_cast<std::uint32_t>(route.activeChannels)});
                if (route.createCaption)
                {
                    const bool pushed = captions_.Push({
                        CaptionSpeaker::System,
                        item.text,
                        input.timestampSeconds,
                        std::max(1.0, cue.minimumVisibleSeconds),
                        item.key,
                        true,
                        cue.severity == CueSeverity::Critical});
                    audit_.Record({
                        pushed
                            ? PresentationAuditKind::CaptionShown
                            : PresentationAuditKind::CaptionDropped,
                        input.timestampSeconds,
                        item.key,
                        0});
                }
                if (preferences_.announcementsEnabled && route.showText)
                {
                    AccessibilityAnnouncement announcement;
                    announcement.text = item.text;
                    announcement.timestampSeconds = input.timestampSeconds;
                    announcement.dedupeKey = AnnouncementDedupeKey(item.key);
                    announcement.minimumVisibleSeconds =
                        std::max(0.75, cue.minimumVisibleSeconds);
                    announcement.priority =
                        cue.severity == CueSeverity::Critical
                        ? AnnouncementPriority::Critical
                        : AnnouncementPriority::Important;
                    announcements_.Push(announcement);
                }
            }
            else
            {
                audit_.Record({
                    PresentationAuditKind::CueSuppressed,
                    input.timestampSeconds,
                    item.key, 0});
            }
        }

        if (out.flash.limitedByFrequency ||
            out.flash.limitedByMagnitude)
        {
            audit_.Record({
                PresentationAuditKind::FlashLimited,
                input.timestampSeconds, 0,
                static_cast<std::uint32_t>(
                    out.flash.limitedByFrequency ? 1 : 0) |
                static_cast<std::uint32_t>(
                    out.flash.limitedByMagnitude ? 2 : 0)});
        }
        if (!out.paletteContrastQualified)
        {
            audit_.Record({
                PresentationAuditKind::ContrastFallback,
                input.timestampSeconds, 0, 0});
        }
        captions_.Prune(input.timestampSeconds);
        out.valid = true;
        return out;
    }

    const PresentationPreferences& Preferences() const noexcept
    {
        return preferences_;
    }
    const CaptionTimeline& Captions() const noexcept { return captions_; }
    const AccessibilityAnnouncementQueue& Announcements() const noexcept
    {
        return announcements_;
    }
    const PresentationAudit& Audit() const noexcept { return audit_; }

private:
    PresentationPreferences preferences_{};
    CaptionTimeline captions_{};
    AccessibilityAnnouncementQueue announcements_{};
    FlashSafetyLimiter flash_{};
    PresentationAudit audit_{};
    double lastTimestamp_ = 0.0;
    bool initialized_ = false;
};
} // namespace latebrake::accessibility
