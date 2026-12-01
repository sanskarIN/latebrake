#pragma once

#include "Accessibility/RuntimeResolver.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::accessibility
{
enum class ContinuityIssue : std::uint8_t
{
    None,
    TimeRegression,
    DeviceSwap,
    SteeringJump,
    ThrottleJump,
    BrakeJump,
};

struct ContinuityReport final
{
    ContinuityIssue issue = ContinuityIssue::None;
    double delta = 0.0;
    std::uint64_t previousDevice = 0;
    std::uint64_t currentDevice = 0;
};

class ControlContinuityMonitor final
{
public:
    void Reset() noexcept
    {
        initialized_ = false;
        last_ = {};
        lastDevice_ = 0;
        lastTimestampSeconds_ = 0.0;
    }

    ContinuityReport Observe(
        const DriverCommand& command,
        std::uint64_t deviceToken,
        double timestampSeconds) noexcept
    {
        ContinuityReport report;
        if (!command.Finite() ||
            deviceToken == 0 ||
            !std::isfinite(timestampSeconds) ||
            timestampSeconds < 0.0)
        {
            return report;
        }
        if (initialized_ && timestampSeconds < lastTimestampSeconds_)
        {
            report.issue = ContinuityIssue::TimeRegression;
            report.delta = lastTimestampSeconds_ - timestampSeconds;
            return report;
        }
        if (!initialized_)
        {
            initialized_ = true;
            last_ = command;
            lastDevice_ = deviceToken;
            lastTimestampSeconds_ = timestampSeconds;
            return report;
        }

        if (deviceToken != lastDevice_)
        {
            report.issue = ContinuityIssue::DeviceSwap;
            report.previousDevice = lastDevice_;
            report.currentDevice = deviceToken;
        }
        const double steeringDelta =
            std::abs(command.steering - last_.steering);
        const double throttleDelta =
            std::abs(command.throttle - last_.throttle);
        const double brakeDelta =
            std::abs(command.brake - last_.brake);
        if (report.issue == ContinuityIssue::None &&
            steeringDelta > MaximumSteeringStep)
        {
            report.issue = ContinuityIssue::SteeringJump;
            report.delta = steeringDelta;
        }
        if (report.issue == ContinuityIssue::None &&
            throttleDelta > MaximumPedalStep)
        {
            report.issue = ContinuityIssue::ThrottleJump;
            report.delta = throttleDelta;
        }
        if (report.issue == ContinuityIssue::None &&
            brakeDelta > MaximumPedalStep)
        {
            report.issue = ContinuityIssue::BrakeJump;
            report.delta = brakeDelta;
        }

        last_ = command;
        lastDevice_ = deviceToken;
        lastTimestampSeconds_ = timestampSeconds;
        return report;
    }

private:
    static constexpr double MaximumSteeringStep = 0.85;
    static constexpr double MaximumPedalStep = 0.9;

    DriverCommand last_{};
    std::uint64_t lastDevice_ = 0;
    double lastTimestampSeconds_ = 0.0;
    bool initialized_ = false;
};
} // namespace latebrake::accessibility
