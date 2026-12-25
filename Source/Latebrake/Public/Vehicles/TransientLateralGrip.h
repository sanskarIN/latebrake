#pragma once

#include "Vehicles/LateralGripBudget.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
// A Simulation Inspired player-facing approximation. Chassis slip and the
// existing friction-circle result are measured once per admitted frame.
// This policy neither owns Chaos contacts nor estimates tire forces at
// individual wheels.
struct TransientLateralGripSample final
{
    double DeltaSeconds = 0.0;
    double ForwardCmPerSecond = 0.0;
    double LateralCmPerSecond = 0.0;
    LateralGripOutput SteadyGrip{};
    bool SimulationInspired = false;
    bool HasDriveContact = false;
    bool HandbrakeActive = false;
};

struct TransientLateralGripOutput final
{
    bool Valid = false;
    bool RelaxationApplied = false;
    double RightForce = 0.0;
};

inline constexpr double LateralRelaxationLengthCm = 120.0;
inline constexpr double LateralRelaxationMinimumSpeedCmPerSecond = 450.0;
inline constexpr double LateralRelaxationFullSpeedCmPerSecond = 1000.0;
inline constexpr double LateralRelaxationMaximumSpeedCmPerSecond = 15000.0;

class TransientLateralGrip final
{
public:
    // Observe starts afresh after an interruption rather than applying
    // stored force on a different contact, heading, or control mode.
    void Suspend() noexcept
    {
        EndpointMagnitude = 0.0;
        PreviousDirection = 0;
        PreviousTravelDirection = 0;
    }

    TransientLateralGripOutput Observe(TransientLateralGripSample sample) noexcept
    {
        // Arcade was not retuned. Still rely on the original frame-level
        // owner for numerical validity and contact scale.
        if (!sample.SteadyGrip.Valid ||
            !std::isfinite(sample.SteadyGrip.RightForce))
        {
            Suspend();
            return {};
        }
        const double targetForce = sample.SteadyGrip.RightForce;
        if (!sample.SimulationInspired)
        {
            Suspend();
            return {true, false, targetForce};
        }
        if (!std::isfinite(sample.DeltaSeconds) ||
            sample.DeltaSeconds <= 0.0 ||
            sample.DeltaSeconds > MaximumLateralFrameSeconds ||
            !std::isfinite(sample.ForwardCmPerSecond) ||
            std::abs(sample.ForwardCmPerSecond) > LateralRelaxationMaximumSpeedCmPerSecond ||
            !std::isfinite(sample.LateralCmPerSecond) ||
            std::abs(sample.LateralCmPerSecond) > LateralRelaxationMaximumSpeedCmPerSecond ||
            (targetForce != 0.0 &&
                (sample.LateralCmPerSecond == 0.0 ||
                 std::signbit(targetForce) == std::signbit(sample.LateralCmPerSecond))))
        {
            Suspend();
            return {};
        }
        if (!sample.HasDriveContact || targetForce == 0.0)
        {
            Suspend();
            return {true, false, 0.0};
        }

        // Near walking speed there is no rolling-distance memory. A
        // deliberate handbrake slide also keeps its existing force law.
        const double speed = std::abs(sample.ForwardCmPerSecond);
        if (sample.HandbrakeActive ||
            speed <= LateralRelaxationMinimumSpeedCmPerSecond)
        {
            Suspend();
            return {true, false, targetForce};
        }

        const int direction = std::signbit(sample.LateralCmPerSecond) ? -1 : 1;
        const int travel = std::signbit(sample.ForwardCmPerSecond) ? -1 : 1;
        if (direction != PreviousDirection || travel != PreviousTravelDirection)
        {
            EndpointMagnitude = 0.0;
            PreviousDirection = direction;
            PreviousTravelDirection = travel;
        }
        const double target = std::abs(targetForce);
        // If braking, road grip or sampled slip reduces this frame's cap,
        // discard any older surplus immediately; never feed energy back.
        const double start = std::min(EndpointMagnitude, target);
        const double step = (speed / LateralRelaxationLengthCm) * sample.DeltaSeconds;
        const double change = target - start;
        const double approach = -std::expm1(-step);
        EndpointMagnitude = std::min(target, start + change * approach);

        // Exact mean for the exponential ramp with this frame's fixed
        // speed and target. At tiny steps use the Taylor form of
        // 1 - (1-exp(-step))/step to avoid subtractive cancellation.
        const double meanApproach = step < 1.0e-4
            ? step * (0.5 - step * (1.0 / 6.0 - step / 24.0))
            : 1.0 - approach / step;
        const double mean = std::clamp(start + change * meanApproach, 0.0, target);
        const double progress = std::min(1.0,
            (speed - LateralRelaxationMinimumSpeedCmPerSecond) /
            (LateralRelaxationFullSpeedCmPerSecond - LateralRelaxationMinimumSpeedCmPerSecond));
        const double blend = progress * progress * (3.0 - 2.0 * progress);
        const double magnitude = std::clamp(
            (1.0 - blend) * target + blend * mean, 0.0, target);
        return {true, true, std::copysign(magnitude, targetForce)};
    }

private:
    double EndpointMagnitude = 0.0;
    int PreviousDirection = 0;
    int PreviousTravelDirection = 0;
};
} // namespace latebrake
