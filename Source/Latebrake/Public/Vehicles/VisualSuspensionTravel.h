#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace latebrake
{
// Render-only travel relative to the original decorative wheel center.
// The existing chassis, contact probes, race clock and force model are
// authoritative. This query cannot supply contact or force information.
inline constexpr double VisualSuspensionMinCm = -9.0;
inline constexpr double VisualSuspensionMaxCm = 7.0;
inline constexpr double VisualSuspensionRadiusCm = 29.0;
inline constexpr double VisualSuspensionProbeAboveCm = 18.0;
inline constexpr double VisualSuspensionProbeBelowCm = 48.0;
inline constexpr double VisualSuspensionTraceCm =
    VisualSuspensionProbeAboveCm + VisualSuspensionProbeBelowCm;
inline constexpr double VisualSuspensionNeutralDistanceCm =
    VisualSuspensionProbeAboveCm + VisualSuspensionRadiusCm;

struct VisualSuspensionMount final
{
    double X, Y, Z;
};

// Physical centimeters in chassis axes, before root-scale compensation.
// Keep the probe at this mount, not at the previously displaced wheel.
inline constexpr VisualSuspensionMount VisualSuspensionNominalMount(
    std::size_t corner) noexcept
{
    if (corner >= 4) return {};
    return {corner < 2 ? 122.0 : -122.0,
        corner % 2 == 0 ? -94.0 : 94.0, -22.0};
}

enum class VisualSuspensionObservation { Unavailable, Airborne, Ground };

struct VisualSuspensionProbe final
{
    VisualSuspensionObservation Observation = VisualSuspensionObservation::Unavailable;
    double DistanceCm = 0.0;
    double NormalUp = 0.0;
};

struct VisualSuspensionTarget final
{
    bool Valid = false;
    double OffsetCm = 0.0;
};

inline VisualSuspensionTarget ResolveVisualSuspensionTarget(
    VisualSuspensionProbe probe) noexcept
{
    if (probe.Observation == VisualSuspensionObservation::Airborne)
        return {true, VisualSuspensionMinCm};
    if (probe.Observation != VisualSuspensionObservation::Ground ||
        !std::isfinite(probe.DistanceCm) || probe.DistanceCm < 0.0 ||
        probe.DistanceCm > VisualSuspensionTraceCm ||
        !std::isfinite(probe.NormalUp) || probe.NormalUp < 0.65 ||
        probe.NormalUp > 1.00001)
        return {};
    // The ray intersects a plane below the mount. On a slope, the tire
    // radius along the probe axis is radius / cos(slope). Restrict slopes
    // above to keep vertical wall contacts out of the visual model.
    const double radiusAlongProbe = VisualSuspensionRadiusCm /
        std::min(probe.NormalUp, 1.0);
    return {true, std::clamp(VisualSuspensionProbeAboveCm +
        radiusAlongProbe - probe.DistanceCm,
        VisualSuspensionMinCm, VisualSuspensionMaxCm)};
}

inline double AdvanceVisualSuspension(double previousCm, double dt,
    VisualSuspensionProbe probe) noexcept
{
    if (!std::isfinite(previousCm)) previousCm = 0.0;
    previousCm = std::clamp(previousCm, VisualSuspensionMinCm, VisualSuspensionMaxCm);
    if (!std::isfinite(dt) || dt <= 0.0 || dt > 0.25) return previousCm;
    const auto target = ResolveVisualSuspensionTarget(probe);
    if (!target.Valid) return previousCm;
    // Exact first-order response for a constant target, independent of
    // the frame rate. Compression is quicker than rebound. No overshoot.
    const double response = target.OffsetCm > previousCm ? 22.0 : 12.0;
    const double alpha = -std::expm1(-response * dt);
    return std::clamp(previousCm + (target.OffsetCm - previousCm) * alpha,
        VisualSuspensionMinCm, VisualSuspensionMaxCm);
}
} // namespace latebrake
