#pragma once

#include <algorithm>
#include <cmath>

namespace latebrake
{
// Render-only anti-aliasing proxy. A speed hysteresis and dwell keep the
// spoke representation stable across frame rates and small speed changes.
// The actual wheel angle and steering are always integrated separately.
inline constexpr double WheelSweepEnterCmPerSecond = 1500.0;
inline constexpr double WheelSweepExitCmPerSecond = 1000.0;
inline constexpr double WheelSweepStopCmPerSecond = 50.0;
inline constexpr double WheelSweepEnterSeconds = 0.12;
inline constexpr double WheelSweepExitSeconds = 0.18;

struct WheelSweepPresentation final
{
    bool Swept = false;
    double PendingSeconds = 0.0;
};

inline WheelSweepPresentation AdvanceWheelSweep(
    WheelSweepPresentation previous, double signedRollingSpeed, double dt) noexcept
{
    if (!std::isfinite(signedRollingSpeed) || std::abs(signedRollingSpeed)>20000.0 ||
        !std::isfinite(dt) || dt<=0.0 || dt>0.25 ||
        !std::isfinite(previous.PendingSeconds) || previous.PendingSeconds<0.0 ||
        previous.PendingSeconds>=(previous.Swept ? WheelSweepExitSeconds : WheelSweepEnterSeconds))
        return {};
    const double speed = std::abs(signedRollingSpeed);
    if (speed<=WheelSweepStopCmPerSecond) return {};
    const bool wantsChange = previous.Swept ? speed<=WheelSweepExitCmPerSecond
                                            : speed>=WheelSweepEnterCmPerSecond;
    if (!wantsChange) return {previous.Swept,0.0};
    const double delay = previous.Swept ? WheelSweepExitSeconds : WheelSweepEnterSeconds;
    const double accumulated = previous.PendingSeconds + dt;
    if (accumulated+1e-12>=delay) return {!previous.Swept,0.0};
    return {previous.Swept,accumulated};
}
} // namespace latebrake
