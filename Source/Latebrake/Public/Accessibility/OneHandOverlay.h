#pragma once

#include "Accessibility/TouchAccessibility.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::accessibility
{
enum class OverlayControlKind : std::uint8_t
{
    Steering,
    Throttle,
    Brake,
    Pause,
    Recover,
    Camera,
};

struct OverlayControl final
{
    OverlayControlKind kind = OverlayControlKind::Steering;
    double x = 0.0;
    double y = 0.0;
    double width = 0.0;
    double height = 0.0;
    bool holdControl = false;

    bool Valid() const noexcept
    {
        return std::isfinite(x) && std::isfinite(y) &&
               std::isfinite(width) && std::isfinite(height) &&
               x >= 0.0 && y >= 0.0 &&
               width > 0.0 && height > 0.0;
    }
};

struct OneHandOverlayPlan final
{
    std::array<OverlayControl, 6> controls{};
    std::size_t count = 0;
    TouchHandedness handedness = TouchHandedness::Balanced;
    bool valid = false;
};

inline bool OverlayRectsOverlap(
    const OverlayControl& a,
    const OverlayControl& b,
    double spacing) noexcept
{
    if (!a.Valid() || !b.Valid() ||
        !std::isfinite(spacing) || spacing < 0.0)
    {
        return true;
    }
    return a.x < b.x + b.width + spacing &&
           a.x + a.width + spacing > b.x &&
           a.y < b.y + b.height + spacing &&
           a.y + a.height + spacing > b.y;
}

inline OneHandOverlayPlan BuildOneHandOverlay(
    const TouchAccessibilityPreferences& preferences,
    double viewportWidth,
    double viewportHeight,
    double dpiScale) noexcept
{
    OneHandOverlayPlan out;
    const auto metrics = ResolveTouchLayout(
        preferences, viewportWidth, viewportHeight, dpiScale);
    if (!metrics.valid ||
        !std::isfinite(viewportWidth) ||
        !std::isfinite(viewportHeight))
    {
        return out;
    }
    out.handedness = preferences.handedness;
    const double target = metrics.minimumTargetPixels;
    const double gap = std::max(8.0 * dpiScale, target * 0.10);
    const double inset = metrics.edgeInsetPixels;
    const bool right =
        preferences.handedness != TouchHandedness::LeftDominant;
    const double columnX = right
        ? viewportWidth - inset - target
        : inset;
    const double secondX = right
        ? columnX - target - gap
        : columnX + target + gap;
    const double baseY = viewportHeight - inset - target;

    auto add = [&](OverlayControlKind kind,
                   double x, double y,
                   bool hold) noexcept {
        if (out.count >= out.controls.size())
        {
            return;
        }
        out.controls[out.count++] = {
            kind, x, y, target, target, hold
        };
    };

    add(OverlayControlKind::Throttle, columnX, baseY, true);
    add(OverlayControlKind::Brake, secondX, baseY, true);
    add(OverlayControlKind::Steering,
        right ? secondX : columnX,
        baseY - target - gap,
        true);
    add(OverlayControlKind::Pause,
        right ? columnX : secondX,
        baseY - target - gap,
        false);
    add(OverlayControlKind::Recover,
        columnX,
        baseY - 2.0 * (target + gap),
        false);
    add(OverlayControlKind::Camera,
        secondX,
        baseY - 2.0 * (target + gap),
        false);

    const double spacing = std::max(2.0, 4.0 * dpiScale);
    for (std::size_t i = 0; i < out.count; ++i)
    {
        const auto& control = out.controls[i];
        if (!control.Valid() ||
            control.x + control.width > viewportWidth + 1e-9 ||
            control.y + control.height > viewportHeight + 1e-9)
        {
            return OneHandOverlayPlan{};
        }
        for (std::size_t j = i + 1; j < out.count; ++j)
        {
            if (OverlayRectsOverlap(control, out.controls[j], spacing))
            {
                return OneHandOverlayPlan{};
            }
        }
    }
    out.valid = true;
    return out;
}

inline const OverlayControl* OverlayControlAt(
    const OneHandOverlayPlan& plan,
    double x,
    double y) noexcept
{
    if (!plan.valid ||
        !std::isfinite(x) || !std::isfinite(y))
    {
        return nullptr;
    }
    for (std::size_t i = 0; i < plan.count; ++i)
    {
        const auto& c = plan.controls[i];
        if (x >= c.x && x <= c.x + c.width &&
            y >= c.y && y <= c.y + c.height)
        {
            return &c;
        }
    }
    return nullptr;
}
} // namespace latebrake::accessibility
