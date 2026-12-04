#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace latebrake
{
// World-space receipts belong only to the decorative wheel animator.
// A failed receipt cannot modify physics, traction, input, or race progress.
struct WheelMotionPoint final
{
    double X = 0.0;
    double Y = 0.0;
    double Z = 0.0;
    double SpeedCmPerSecond = 0.0;
};

inline constexpr std::size_t WheelMotionPointCount = 4;
inline constexpr double WheelMotionMaxSpeedCmPerSecond = 20000.0;
inline constexpr double WheelMotionMaxDeltaSeconds = 0.25;
inline constexpr double WheelMotionDisplacementToleranceCm = 25.0;

// The witness is advanced *only* after a full, physically plausible frame.
// Sudden teleports, stale samples and invalid coordinates revoke the entire
// quartet; no corner gets permission based on another corner's good sample.
class WheelMotionContinuity final
{
public:
    void Reset() noexcept
    {
        LastPoints = {};
        HasPrevious = false;
    }

    bool HasWitness() const noexcept { return HasPrevious; }

    bool Observe(double dt, const std::array<WheelMotionPoint, WheelMotionPointCount>& points) noexcept
    {
        if (!std::isfinite(dt) || dt <= 0.0 || dt > WheelMotionMaxDeltaSeconds)
        {
            Reset();
            return false;
        }
        for (const auto& point : points)
        {
            if (!std::isfinite(point.X) || !std::isfinite(point.Y) ||
                !std::isfinite(point.Z) || !std::isfinite(point.SpeedCmPerSecond) ||
                point.SpeedCmPerSecond < 0.0 ||
                point.SpeedCmPerSecond > WheelMotionMaxSpeedCmPerSecond)
            {
                Reset();
                return false;
            }
        }
        if (HasPrevious)
        {
            for (std::size_t i = 0; i < points.size(); ++i)
            {
                const auto& now = points[i];
                const auto& prior = LastPoints[i];
                const double distance = std::hypot(
                    std::hypot(now.X - prior.X, now.Y - prior.Y),
                    now.Z - prior.Z);
                const double envelope = std::max(now.SpeedCmPerSecond,
                    prior.SpeedCmPerSecond) * dt + WheelMotionDisplacementToleranceCm;
                if (!std::isfinite(distance) || distance > envelope)
                {
                    Reset();
                    return false;
                }
            }
        }
        LastPoints = points;
        HasPrevious = true;
        return true;
    }

private:
    std::array<WheelMotionPoint, WheelMotionPointCount> LastPoints{};
    bool HasPrevious = false;
};
} // namespace latebrake
