#pragma once

#include "AI/RivalPilot.h"
#include <algorithm>
#include <cmath>

namespace latebrake
{
// Simulation-inspired, post-placement motor cap. Never steers, moves a
// chassis, creates a brake on valid input or alters a recovery outcome.
class RivalRejoinPace final
{
public:
    static constexpr double InitialThrottleCap = 0.32;
    static constexpr double RampSeconds = 0.80;
    static constexpr double MaxFrameSeconds = 0.10;

    void Reset() noexcept { Active = false; PoweredSeconds = 0.0; }
    void Suspend() noexcept { PoweredSeconds = 0.0; }
    bool IsActive() const noexcept { return Active; }

    void OnRecoveryResult(bool verifiedInSimulation) noexcept
    {
        Reset();
        Active = verifiedInSimulation;
    }

    PilotCommand Apply(PilotCommand command, double dt, bool simulation) noexcept
    {
        if (!simulation)
        {
            Reset();
            return command;
        }
        if (!Active)
        {
            return command;
        }
        if (!std::isfinite(dt) || dt <= 0.0 || dt > MaxFrameSeconds ||
            !std::isfinite(command.Throttle) ||
            std::abs(command.Throttle) > 1.0 ||
            !std::isfinite(command.Steering) ||
            std::abs(command.Steering) > 1.0)
        {
            Suspend();
            return {};
        }
        if (command.Arrived || command.Brake || command.Throttle <= 0.0)
        {
            // The next positive command must not consume time spent
            // stopped behind traffic or holding the corner brake.
            Suspend();
            return command;
        }
        const double cap = InitialThrottleCap + (1.0 - InitialThrottleCap)
            * (PoweredSeconds / RampSeconds);
        command.Throttle = std::min(command.Throttle, cap);
        PoweredSeconds = std::min(RampSeconds, PoweredSeconds + dt);
        if (PoweredSeconds >= RampSeconds - 1.0e-9)
        {
            Reset();
        }
        return command;
    }

private:
    bool Active = false;
    double PoweredSeconds = 0.0;
};
} // namespace latebrake
