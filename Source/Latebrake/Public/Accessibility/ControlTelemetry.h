#pragma once

#include "Accessibility/AssistedInputPolicy.h"
#include "Accessibility/ControlTypes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::accessibility
{
struct ControlTelemetryFrame final
{
    double timestampSeconds = 0.0;
    DriverCommand command{};
    InputDeviceKind device = InputDeviceKind::Unknown;
    bool assistanceApplied = false;
    bool focus = true;

    bool Valid() const noexcept
    {
        return std::isfinite(timestampSeconds) &&
               timestampSeconds >= 0.0 &&
               command.Finite();
    }
};

struct ControlTelemetrySummary final
{
    std::uint64_t frames = 0;
    std::uint64_t assistedFrames = 0;
    std::uint64_t focusLostFrames = 0;
    std::array<std::uint64_t, 5> deviceFrames{};
    double durationSeconds = 0.0;
    double meanAbsoluteSteering = 0.0;
    double meanThrottle = 0.0;
    double meanBrake = 0.0;
    double peakAbsoluteSteering = 0.0;
    double peakThrottle = 0.0;
    double peakBrake = 0.0;
    double handbrakeFraction = 0.0;
};

class ControlTelemetryAccumulator final
{
public:
    void Reset() noexcept
    {
        *this = {};
    }

    bool Observe(const ControlTelemetryFrame& frame) noexcept
    {
        if (!frame.Valid() ||
            (hasTime_ && frame.timestampSeconds < lastTimestampSeconds_))
        {
            return false;
        }
        const double steering = std::clamp(frame.command.steering, -1.0, 1.0);
        const double throttle = std::clamp(frame.command.throttle, 0.0, 1.0);
        const double brake = std::clamp(frame.command.brake, 0.0, 1.0);
        ++frames_;
        assistedFrames_ += frame.assistanceApplied ? 1u : 0u;
        focusLostFrames_ += frame.focus ? 0u : 1u;
        handbrakeFrames_ += frame.command.handbrake ? 1u : 0u;
        const auto deviceIndex = static_cast<std::size_t>(frame.device);
        if (deviceIndex < deviceFrames_.size())
        {
            ++deviceFrames_[deviceIndex];
        }
        sumAbsoluteSteering_ += std::abs(steering);
        sumThrottle_ += throttle;
        sumBrake_ += brake;
        peakAbsoluteSteering_ = std::max(peakAbsoluteSteering_, std::abs(steering));
        peakThrottle_ = std::max(peakThrottle_, throttle);
        peakBrake_ = std::max(peakBrake_, brake);
        if (!hasTime_)
        {
            firstTimestampSeconds_ = frame.timestampSeconds;
            hasTime_ = true;
        }
        lastTimestampSeconds_ = frame.timestampSeconds;
        return true;
    }

    ControlTelemetrySummary Summary() const noexcept
    {
        ControlTelemetrySummary result;
        result.frames = frames_;
        result.assistedFrames = assistedFrames_;
        result.focusLostFrames = focusLostFrames_;
        result.deviceFrames = deviceFrames_;
        result.durationSeconds =
            hasTime_ ? lastTimestampSeconds_ - firstTimestampSeconds_ : 0.0;
        if (frames_ > 0)
        {
            const double denominator = static_cast<double>(frames_);
            result.meanAbsoluteSteering = sumAbsoluteSteering_ / denominator;
            result.meanThrottle = sumThrottle_ / denominator;
            result.meanBrake = sumBrake_ / denominator;
            result.handbrakeFraction =
                static_cast<double>(handbrakeFrames_) / denominator;
        }
        result.peakAbsoluteSteering = peakAbsoluteSteering_;
        result.peakThrottle = peakThrottle_;
        result.peakBrake = peakBrake_;
        return result;
    }

private:
    std::uint64_t frames_ = 0;
    std::uint64_t assistedFrames_ = 0;
    std::uint64_t focusLostFrames_ = 0;
    std::uint64_t handbrakeFrames_ = 0;
    std::array<std::uint64_t, 5> deviceFrames_{};
    double firstTimestampSeconds_ = 0.0;
    double lastTimestampSeconds_ = 0.0;
    double sumAbsoluteSteering_ = 0.0;
    double sumThrottle_ = 0.0;
    double sumBrake_ = 0.0;
    double peakAbsoluteSteering_ = 0.0;
    double peakThrottle_ = 0.0;
    double peakBrake_ = 0.0;
    bool hasTime_ = false;
};
} // namespace latebrake::accessibility
