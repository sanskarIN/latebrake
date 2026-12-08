#pragma once

#include "Track/CircuitLayout.h"
#include "Vehicles/VehicleWheelLayout.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
// Projected visual tire discs overlap the authored asphalt union only
// when the nearest point on at least one slab is within tire radius.
// This is NOT a wheel-ground trace, a contact patch or a Chaos result.
inline bool IsNearStarterRoadTireRadius(CircuitPoint position) noexcept
{
    if (!std::isfinite(position.X) || !std::isfinite(position.Y))
        return false;
    constexpr double radius = VehicleVisualWheelRadiusCm;
    for (const auto& slab : StarterRoadSlabs)
    {
        const double x = std::abs(position.X - slab.Center.X) - slab.HalfX;
        const double y = std::abs(position.Y - slab.Center.Y) - slab.HalfY;
        // Reject a separating axis before squaring; even finite extreme
        // coordinates cannot overflow the near-corner distance test.
        if (x > radius || y > radius) continue;
        const double dx = std::max(0.0, x);
        const double dy = std::max(0.0, y);
        if (dx * dx + dy * dy <= radius * radius) return true;
    }
    return false;
}

inline bool IsValidStarterWheelFootprintPose(
    CircuitPoint center, double headingDegrees) noexcept
{
    // Physics positions beyond 1 km are not valid steward evidence.
    constexpr double MaximumAuditDistanceCm = 100000.0;
    return std::isfinite(center.X) && std::isfinite(center.Y) &&
        std::isfinite(headingDegrees) &&
        std::abs(center.X) <= MaximumAuditDistanceCm &&
        std::abs(center.Y) <= MaximumAuditDistanceCm;
}

struct TrackLimitsFootprint final
{
    bool Valid = false;
    int WheelsNearPavement = 0;
    bool FullyOffPavement = false;
};

inline TrackLimitsFootprint ObserveStarterWheelFootprint(
    CircuitPoint center, double headingDegrees) noexcept
{
    if (!IsValidStarterWheelFootprintPose(center, headingDegrees)) return {};
    constexpr double Pi = 3.14159265358979323846;
    const double yaw = std::remainder(headingDegrees, 360.0) * Pi / 180.0;
    const double cosine = std::cos(yaw);
    const double sine = std::sin(yaw);
    if (!std::isfinite(cosine) || !std::isfinite(sine)) return {};
    int near = 0;
    for (const CircuitPoint local : VehicleVisualWheelLocalXY)
    {
        const CircuitPoint projected{
            center.X + cosine * local.X - sine * local.Y,
            center.Y + sine * local.X + cosine * local.Y
        };
        if (!std::isfinite(projected.X) || !std::isfinite(projected.Y))
            return {}; // No penalty when projection overflows.
        near += IsNearStarterRoadTireRadius(projected) ? 1 : 0;
    }
    return {true, near, near == 0};
}
} // namespace latebrake
