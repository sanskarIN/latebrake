#pragma once

#include "Vehicles/VisualSuspensionTravel.h"
#include "Vehicles/WheelSpeedPresentation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace latebrake
{
// Visual articulation only. No wheel-contact, slip, traction or suspension
// authority. Inputs are measured chassis point velocities in body axes.
// Order is front-left, front-right, rear-left, rear-right (+Y is right).
inline constexpr std::size_t VisualCornerCount = 4;
inline constexpr double VisualWheelPi = 3.14159265358979323846;
inline constexpr double VisualWheelbaseCm = 244.0;
inline constexpr double VisualTrackWidthCm = 188.0;
inline constexpr double VisualWheelRadiusCm = 29.0;

struct VisualCornerVelocity final
{
    double Forward = 0.0;
    double Right = 0.0;
};

struct FourCornerVisualSample final
{
    double DeltaSeconds = 0.0;
    double SteeringInput = 0.0;
    std::array<VisualCornerVelocity, VisualCornerCount> Velocities{};
    std::array<VisualSuspensionProbe, VisualCornerCount> Suspension{};
};

struct VisualCornerPose final
{
    double RollDegrees = 0.0;
    double SteerDegrees = 0.0;
    double SuspensionOffsetCm = 0.0;
    WheelSweepPresentation Sweep{};
};

// Positive input turns right, so the right-front corner is inside.
// Derive the center-line angle from a bounded inside-wheel lock, then
// derive each front angle from one common instantaneous turn radius.
// This is presentation geometry, not a replacement for the yaw controller.
inline std::array<double, VisualCornerCount> VisualAckermannTargets(
    double input) noexcept
{
    if (!std::isfinite(input) || std::abs(input) > 1.0 || input == 0.0)
        return {};
    constexpr double radians = VisualWheelPi / 180.0;
    constexpr double maxInside = 30.0 * radians;
    const double inner = std::abs(input) * maxInside;
    // Avoid dividing by tan(inner), which may be subnormal near neutral.
    const double t = std::tan(inner);
    const double outer = std::atan(t / (1.0 + VisualTrackWidthCm * t /
        VisualWheelbaseCm));
    return input > 0.0
        ? std::array<double, VisualCornerCount>{outer / radians, inner / radians, 0.0, 0.0}
        : std::array<double, VisualCornerCount>{-inner / radians, -outer / radians, 0.0, 0.0};
}

class FourCornerVisualMotion final
{
public:
    static constexpr double MaxDeltaSeconds = 0.25;
    static constexpr double MaxPointSpeedCmPerSecond = 20000.0;
    static constexpr double SteeringResponsePerSecond = 14.0;

    void Reset() noexcept { Poses = {}; }

    // Freeze each wheel's phase, rather than snapping rims to a common
    // orientation on pause/focus loss. Steering returns to neutral;
    // freeze suspension travel too, until a fresh valid live sample.
    void Suspend() noexcept
    {
        for (auto& pose : Poses)
        {
            pose.SteerDegrees = 0.0;
            pose.Sweep = {}; // frozen wheels should be sharp
        }
    }

    const std::array<VisualCornerPose, VisualCornerCount>& Current() const noexcept
    {
        return Poses;
    }

    bool Advance(const FourCornerVisualSample& sample) noexcept
    {
        if (!std::isfinite(sample.DeltaSeconds) || sample.DeltaSeconds <= 0.0 ||
            sample.DeltaSeconds > MaxDeltaSeconds || !std::isfinite(sample.SteeringInput) ||
            std::abs(sample.SteeringInput) > 1.0)
        {
            Suspend();
            return false;
        }
        for (const auto& velocity : sample.Velocities)
        {
            if (!std::isfinite(velocity.Forward) || !std::isfinite(velocity.Right) ||
                std::hypot(velocity.Forward, velocity.Right) > MaxPointSpeedCmPerSecond)
            {
                Suspend();
                return false;
            }
        }

        constexpr double radians = VisualWheelPi / 180.0;
        const auto targets = VisualAckermannTargets(sample.SteeringInput);
        const double halfAlpha = -std::expm1(-SteeringResponsePerSecond *
            sample.DeltaSeconds * 0.5);
        const double alpha = -std::expm1(-SteeringResponsePerSecond * sample.DeltaSeconds);
        auto next = Poses;
        for (std::size_t i = 0; i < VisualCornerCount; ++i)
        {
            const double previous = Poses[i].SteerDegrees;
            const double change = targets[i] - previous;
            // Mid-frame heading approximates rolling during a smooth turn.
            // Lateral chassis motion contributes only along the wheel's
            // heading; a sideways rear slide is not fake longitudinal roll.
            const double heading = (previous + halfAlpha * change) * radians;
            const auto& velocity = sample.Velocities[i];
            const double rollingSpeed = velocity.Forward * std::cos(heading) +
                velocity.Right * std::sin(heading);
            const double delta = rollingSpeed * sample.DeltaSeconds /
                (VisualWheelRadiusCm * radians);
            next[i].RollDegrees = std::remainder(Poses[i].RollDegrees + delta, 360.0);
            next[i].SteerDegrees = i < 2 ? previous + alpha * change : 0.0;
            next[i].Sweep = AdvanceWheelSweep(Poses[i].Sweep, rollingSpeed, sample.DeltaSeconds);
            next[i].SuspensionOffsetCm = AdvanceVisualSuspension(
                Poses[i].SuspensionOffsetCm, sample.DeltaSeconds, sample.Suspension[i]);
            if (!std::isfinite(next[i].RollDegrees) ||
                !std::isfinite(next[i].SteerDegrees))
            {
                Suspend();
                return false;
            }
        }
        // Never commit three valid corners and one rejected corner.
        Poses = next;
        return true;
    }

private:
    std::array<VisualCornerPose, VisualCornerCount> Poses{};
};
} // namespace latebrake
