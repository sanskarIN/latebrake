#pragma once

#include "Controls/ControlDiagnostics.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace latebrake::controls
{
enum class FeedbackChannel : std::uint8_t
{
    Hud,
    Audio,
    Rumble,
    ScreenReader,
    TouchVisual
};

struct FeedbackCue final
{
    FeedbackChannel Channel = FeedbackChannel::Hud;
    DiagnosticSeverity Severity = DiagnosticSeverity::Info;
    std::string_view Token{};
    double DurationSeconds = 0.0;
    double Intensity = 0.0;
    bool Interruptible = true;
    bool Valid = false;
};

struct FeedbackPlan final
{
    std::array<FeedbackCue, 16> Cues{};
    std::size_t Count = 0;
    bool UsesRumble = false;
    bool UsesAudio = false;
    bool UsesScreenReader = false;
    bool Valid = false;
};

inline void AddFeedback(FeedbackPlan& plan, FeedbackCue cue) noexcept
{
    if (!cue.Valid || plan.Count >= plan.Cues.size()) return;
    plan.UsesRumble |= cue.Channel == FeedbackChannel::Rumble;
    plan.UsesAudio |= cue.Channel == FeedbackChannel::Audio;
    plan.UsesScreenReader |= cue.Channel == FeedbackChannel::ScreenReader;
    plan.Cues[plan.Count++] = cue;
}

inline FeedbackPlan BuildFeedbackPlan(const DiagnosticReport& diagnostics,
                                      const AccessibilityOptions& accessibility) noexcept
{
    FeedbackPlan plan;
    if (!diagnostics.Valid || !accessibility.Valid()) return plan;
    for (std::size_t i = 0; i < diagnostics.Count && plan.Count < plan.Cues.size(); ++i)
    {
        const auto& entry = diagnostics.Entries[i];
        if (!entry.Valid) continue;
        const auto token = DiagnosticName(entry.Code);
        AddFeedback(plan, {FeedbackChannel::Hud, entry.Severity, token,
            entry.Severity >= DiagnosticSeverity::Error ? 4.0 : 2.0, 1.0, true, true});
        if (entry.Severity >= DiagnosticSeverity::Error)
        {
            AddFeedback(plan, {FeedbackChannel::ScreenReader, entry.Severity, token,
                0.0, 1.0, false, true});
            if (accessibility.RumbleScale > 0.0)
                AddFeedback(plan, {FeedbackChannel::Rumble, entry.Severity, token,
                    0.12, 0.25 * accessibility.RumbleScale, true, true});
        }
    }
    plan.Valid = true;
    return plan;
}

} // namespace latebrake::controls
