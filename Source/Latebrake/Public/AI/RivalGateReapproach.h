#pragma once

#include "AI/RivalGateRunThrough.h"
#include "AI/RivalPilot.h"
#include "AI/RivalRouteProgress.h"
#include "Racing/CircuitGateCrossing.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
struct RivalGateAim final
{
    CircuitPoint Target{};
    bool Reapproaching = false;
};

// A bounded second approach after a missed directional gate. It never
// accepts a crossing, skips an index, moves a chassis or requests recovery.
class RivalGateReapproach final
{
public:
    static constexpr double OvershootDistanceCm =
        RivalGateRunThroughDistanceCm + 100.0;
    static constexpr double EntryDwellSeconds = 0.20;
    static constexpr double MaximumDurationSeconds = 4.0;
    static constexpr double ApproachAimDistanceCm = 700.0;
    static constexpr double ApproachReleaseDistanceCm = 450.0;
    static constexpr double ReapproachThrottleCeiling = 0.35;
    static constexpr double ReapproachSpeedCeilingCmPerSecond = 850.0;

    void Reset() noexcept { *this = {}; }

    RivalGateAim Update(int gate, CircuitPoint position, double dt,
                        bool simulation) noexcept
    {
        const RivalGateAim normal{RivalGateRunThroughPoint(gate), false};
        if (!simulation || !IsCircuitGate(gate))
        {
            Reset();
            return normal;
        }
        if (ObservedGate != gate)
        {
            Reset();
            ObservedGate = gate;
        }

        if (!RivalRouteProgress::HasQualifiedFrameTime(dt) ||
            !IsOnPavedSurface(position) ||
            (HasPrevious && std::hypot(position.X - Previous.X,
                position.Y - Previous.Y) > GateMaxFrameTravelCm))
        {
            if (Active) Retired = true;
            Active = false;
            HasPrevious = false;
            Dwell = 0.0;
            return normal;
        }

        const auto center = CircuitGate(gate);
        const auto forwardAim = normal.Target;
        const double dx = (forwardAim.X - center.X) /
            RivalGateRunThroughDistanceCm;
        const double dy = (forwardAim.Y - center.Y) /
            RivalGateRunThroughDistanceCm;
        const double along =
            (position.X - center.X) * dx + (position.Y - center.Y) * dy;
        const double side =
            (position.Y - center.Y) * dx - (position.X - center.X) * dy;
        const bool wasObserved = HasPrevious;
        HasPrevious = true;
        Previous = position;

        if (Active)
        {
            Elapsed += dt;
            if (Elapsed >= MaximumDurationSeconds - 1.0e-9 ||
                (along <= -ApproachReleaseDistanceCm &&
                 std::abs(side) <= 0.8 * GateLateralHalfWidthCm))
            {
                Active = false;
                Retired = true;
                return normal;
            }
        }
        else if (!Retired)
        {
            // One isolated position is not evidence of sustained overshoot.
            if (along >= OvershootDistanceCm &&
                along <= 2.0 * OvershootDistanceCm)
            {
                if (wasObserved && WasBeyond) Dwell += dt;
                WasBeyond = true;
                if (Dwell >= EntryDwellSeconds - 1.0e-9)
                {
                    Active = true;
                    Elapsed = 0.0;
                }
            }
            else
            {
                WasBeyond = false;
                Dwell = 0.0;
            }
        }
        if (!Active) return normal;

        const CircuitPoint returnAim{
            center.X - dx * ApproachAimDistanceCm,
            center.Y - dy * ApproachAimDistanceCm};
        return {returnAim, true};
    }

    static PilotCommand LimitReturnPace(PilotCommand command, double speed) noexcept
    {
        if (!std::isfinite(speed) || speed < 0.0) return {};
        if (command.Brake || command.Arrived) return command;
        if (speed > ReapproachSpeedCeilingCmPerSecond)
        {
            command.Brake = true;
            command.Throttle = 0.0;
        }
        else
        {
            command.Throttle = std::min(command.Throttle, ReapproachThrottleCeiling);
        }
        return command;
    }

private:
    int ObservedGate = -1;
    CircuitPoint Previous{};
    bool HasPrevious = false;
    bool WasBeyond = false;
    bool Active = false;
    bool Retired = false;
    double Dwell = 0.0;
    double Elapsed = 0.0;
};
} // namespace latebrake
