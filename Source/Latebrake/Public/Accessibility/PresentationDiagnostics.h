#pragma once

#include "Accessibility/ColorContrast.h"
#include "Accessibility/HudAccessibilityLayout.h"
#include "Accessibility/MenuFocusGraph.h"
#include "Accessibility/SubtitlePresentation.h"
#include "Accessibility/VisualCuePolicy.h"

#include <cstdint>

namespace latebrake::accessibility
{
enum class PresentationDiagnosticFlag : std::uint32_t
{
    None = 0,
    InvalidPreferences = 1u << 0,
    LowContrast = 1u << 1,
    MissingCueRedundancy = 1u << 2,
    InvalidFocusGraph = 1u << 3,
    InvalidCaptionStyle = 1u << 4,
    InvalidHudLayout = 1u << 5,
};

inline constexpr PresentationDiagnosticFlag operator|(
    PresentationDiagnosticFlag left,
    PresentationDiagnosticFlag right) noexcept
{
    return static_cast<PresentationDiagnosticFlag>(
        static_cast<std::uint32_t>(left) |
        static_cast<std::uint32_t>(right));
}

inline constexpr bool HasFlag(
    PresentationDiagnosticFlag value,
    PresentationDiagnosticFlag flag) noexcept
{
    return (static_cast<std::uint32_t>(value) &
            static_cast<std::uint32_t>(flag)) != 0;
}

struct PresentationDiagnosticReport final
{
    PresentationDiagnosticFlag flags = PresentationDiagnosticFlag::None;
    int issueCount = 0;
    bool ready = false;
};

inline PresentationDiagnosticReport DiagnosePresentation(
    const SemanticPalette& palette,
    const CuePreferences& cues,
    const CaptionStyle& captions,
    const MenuFocusGraph* focusGraph,
    const HudAccessibilityPlan* layout) noexcept
{
    PresentationDiagnosticReport out;
    const auto add = [&](PresentationDiagnosticFlag flag) {
        out.flags = out.flags | flag;
        ++out.issueCount;
    };

    if (!palette.Valid() || !cues.Valid())
    {
        add(PresentationDiagnosticFlag::InvalidPreferences);
    }
    else
    {
        if (!PaletteHasRedundantContrast(palette))
        {
            add(PresentationDiagnosticFlag::LowContrast);
        }
        if (cues.requireRedundancy &&
            !(cues.text || cues.icon))
        {
            add(PresentationDiagnosticFlag::MissingCueRedundancy);
        }
    }
    if (!captions.Valid())
    {
        add(PresentationDiagnosticFlag::InvalidCaptionStyle);
    }
    if (focusGraph && !focusGraph->Validate().valid)
    {
        add(PresentationDiagnosticFlag::InvalidFocusGraph);
    }
    if (layout && !layout->valid)
    {
        add(PresentationDiagnosticFlag::InvalidHudLayout);
    }
    out.ready = out.issueCount == 0;
    return out;
}
} // namespace latebrake::accessibility
