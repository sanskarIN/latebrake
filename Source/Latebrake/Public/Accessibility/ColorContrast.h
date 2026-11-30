#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace latebrake::accessibility
{
struct RgbColor final
{
    double r = 0.0;
    double g = 0.0;
    double b = 0.0;
    double a = 1.0;

    bool Valid() const noexcept
    {
        return std::isfinite(r) && std::isfinite(g) && std::isfinite(b) &&
               std::isfinite(a) &&
               r >= 0.0 && r <= 1.0 &&
               g >= 0.0 && g <= 1.0 &&
               b >= 0.0 && b <= 1.0 &&
               a >= 0.0 && a <= 1.0;
    }
};

inline double SrgbToLinear(double value) noexcept
{
    if (!std::isfinite(value) || value < 0.0 || value > 1.0)
    {
        return 0.0;
    }
    return value <= 0.04045
        ? value / 12.92
        : std::pow((value + 0.055) / 1.055, 2.4);
}

inline double RelativeLuminance(const RgbColor& color) noexcept
{
    if (!color.Valid())
    {
        return 0.0;
    }
    return 0.2126 * SrgbToLinear(color.r) +
           0.7152 * SrgbToLinear(color.g) +
           0.0722 * SrgbToLinear(color.b);
}

inline double ContrastRatio(const RgbColor& first,
                            const RgbColor& second) noexcept
{
    if (!first.Valid() || !second.Valid())
    {
        return 0.0;
    }
    const double a = RelativeLuminance(first);
    const double b = RelativeLuminance(second);
    const double high = std::max(a, b);
    const double low = std::min(a, b);
    return (high + 0.05) / (low + 0.05);
}

inline RgbColor CompositeOver(const RgbColor& foreground,
                              const RgbColor& background) noexcept
{
    if (!foreground.Valid() || !background.Valid())
    {
        return {};
    }
    const double outA =
        foreground.a + background.a * (1.0 - foreground.a);
    if (outA <= 0.0)
    {
        return {};
    }
    return {
        (foreground.r * foreground.a +
         background.r * background.a * (1.0 - foreground.a)) / outA,
        (foreground.g * foreground.a +
         background.g * background.a * (1.0 - foreground.a)) / outA,
        (foreground.b * foreground.a +
         background.b * background.a * (1.0 - foreground.a)) / outA,
        outA,
    };
}

enum class SemanticColorRole : std::uint8_t
{
    Neutral,
    Positive,
    Caution,
    Critical,
    Informational,
    Disabled,
};

struct SemanticPalette final
{
    RgbColor background{0.035, 0.045, 0.060, 1.0};
    RgbColor foreground{0.94, 0.95, 0.97, 1.0};
    RgbColor positive{0.22, 0.82, 0.58, 1.0};
    RgbColor caution{1.0, 0.75, 0.18, 1.0};
    RgbColor critical{1.0, 0.31, 0.34, 1.0};
    RgbColor informational{0.30, 0.68, 1.0, 1.0};
    RgbColor disabled{0.52, 0.55, 0.60, 1.0};

    bool Valid() const noexcept
    {
        return background.Valid() && foreground.Valid() &&
               positive.Valid() && caution.Valid() && critical.Valid() &&
               informational.Valid() && disabled.Valid();
    }

    RgbColor Color(SemanticColorRole role) const noexcept
    {
        switch (role)
        {
            case SemanticColorRole::Positive: return positive;
            case SemanticColorRole::Caution: return caution;
            case SemanticColorRole::Critical: return critical;
            case SemanticColorRole::Informational: return informational;
            case SemanticColorRole::Disabled: return disabled;
            case SemanticColorRole::Neutral:
            default: return foreground;
        }
    }
};

struct ContrastAssessment final
{
    double ratio = 0.0;
    bool normalText = false;
    bool largeText = false;
    bool graphicalObject = false;
    bool valid = false;
};

inline ContrastAssessment AssessContrast(
    const RgbColor& foreground,
    const RgbColor& background) noexcept
{
    ContrastAssessment result;
    if (!foreground.Valid() || !background.Valid())
    {
        return result;
    }
    const auto opaqueForeground = foreground.a < 1.0
        ? CompositeOver(foreground, background)
        : foreground;
    result.ratio = ContrastRatio(opaqueForeground, background);
    result.normalText = result.ratio >= 4.5;
    result.largeText = result.ratio >= 3.0;
    result.graphicalObject = result.ratio >= 3.0;
    result.valid = true;
    return result;
}

inline bool PaletteHasRedundantContrast(
    const SemanticPalette& palette) noexcept
{
    if (!palette.Valid())
    {
        return false;
    }
    if (!AssessContrast(palette.foreground, palette.background).normalText)
    {
        return false;
    }
    for (const auto role : {
        SemanticColorRole::Positive,
        SemanticColorRole::Caution,
        SemanticColorRole::Critical,
        SemanticColorRole::Informational})
    {
        if (!AssessContrast(palette.Color(role), palette.background)
                 .graphicalObject)
        {
            return false;
        }
    }
    return true;
}

inline SemanticPalette HighContrastPalette(bool lightBackground) noexcept
{
    if (lightBackground)
    {
        return {
            {1.0, 1.0, 1.0, 1.0},
            {0.02, 0.02, 0.02, 1.0},
            {0.0, 0.34, 0.14, 1.0},
            {0.44, 0.26, 0.0, 1.0},
            {0.64, 0.0, 0.08, 1.0},
            {0.0, 0.21, 0.58, 1.0},
            {0.34, 0.34, 0.34, 1.0},
        };
    }
    return {
        {0.0, 0.0, 0.0, 1.0},
        {1.0, 1.0, 1.0, 1.0},
        {0.30, 1.0, 0.62, 1.0},
        {1.0, 0.83, 0.34, 1.0},
        {1.0, 0.42, 0.48, 1.0},
        {0.42, 0.78, 1.0, 1.0},
        {0.68, 0.68, 0.68, 1.0},
    };
}
} // namespace latebrake::accessibility
