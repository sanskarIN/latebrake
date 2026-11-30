#pragma once

#include "Controls/ControlInputJournal.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::controls
{
inline constexpr std::size_t ControlTraceCapacity = 2048;

struct ControlTraceFrame final
{
    double ClockSeconds = 0.0;
    double Steering = 0.0;
    double Throttle = 0.0;
    double Brake = 0.0;
    DeviceId ActiveDevice{};
    bool Focused = true;
    bool MenuOpen = false;
    bool DrivingAllowed = true;
    std::uint64_t ProfileRevision = 0;
    bool Valid = false;
};

struct ControlTraceReview final
{
    std::size_t Frames = 0;
    double DurationSeconds = 0.0;
    double SteeringMeanAbs = 0.0;
    double SteeringPeakAbs = 0.0;
    double ThrottleMean = 0.0;
    double BrakeMean = 0.0;
    double SimultaneousPedalSeconds = 0.0;
    double FocusLostSeconds = 0.0;
    double MenuOpenSeconds = 0.0;
    std::uint64_t DeviceChanges = 0;
    std::uint64_t ProfileChanges = 0;
    bool ClockContinuous = false;
    bool Valid = false;
};

class ControlSessionTrace final
{
public:
    void Reset() noexcept
    {
        Frames_ = {};
        Count_ = 0;
        Next_ = 0;
        Total_ = 0;
        Rejected_ = 0;
        LastClock_ = -1.0;
    }

    [[nodiscard]] bool Append(ControlTraceFrame frame) noexcept
    {
        if (!Finite(frame.ClockSeconds) || frame.ClockSeconds < 0.0 ||
            !Finite(frame.Steering) || !Finite(frame.Throttle) || !Finite(frame.Brake) ||
            std::abs(frame.Steering) > 1.001 || frame.Throttle < -ControlEpsilon ||
            frame.Throttle > 1.001 || frame.Brake < -ControlEpsilon || frame.Brake > 1.001 ||
            (LastClock_ >= 0.0 && frame.ClockSeconds <= LastClock_))
        {
            ++Rejected_;
            return false;
        }
        frame.Valid = true;
        Frames_[Next_] = frame;
        Next_ = (Next_ + 1) % ControlTraceCapacity;
        Count_ = std::min(Count_ + 1, ControlTraceCapacity);
        ++Total_;
        LastClock_ = frame.ClockSeconds;
        return true;
    }

    [[nodiscard]] const ControlTraceFrame* OldestFirst(std::size_t index) const noexcept
    {
        if (index >= Count_) return nullptr;
        const auto oldest = (Next_ + ControlTraceCapacity - Count_) % ControlTraceCapacity;
        return &Frames_[(oldest + index) % ControlTraceCapacity];
    }

    [[nodiscard]] ControlTraceReview Review() const noexcept
    {
        ControlTraceReview report;
        if (Count_ < 2) return report;
        const auto* first = OldestFirst(0);
        const auto* last = OldestFirst(Count_ - 1);
        if (!first || !last || !first->Valid || !last->Valid) return report;
        report.Frames = Count_;
        report.DurationSeconds = last->ClockSeconds - first->ClockSeconds;
        if (!Finite(report.DurationSeconds) || report.DurationSeconds <= 0.0) return {};
        double steerArea = 0.0, throttleArea = 0.0, brakeArea = 0.0;
        bool clockContinuous = true;
        for (std::size_t i = 1; i < Count_; ++i)
        {
            const auto* previous = OldestFirst(i - 1);
            const auto* current = OldestFirst(i);
            if (!previous || !current || !previous->Valid || !current->Valid) return {};
            const double dt = current->ClockSeconds - previous->ClockSeconds;
            if (!Finite(dt) || dt <= 0.0 || dt > 1.0) clockContinuous = false;
            steerArea += 0.5 * (std::abs(previous->Steering) + std::abs(current->Steering)) * dt;
            throttleArea += 0.5 * (previous->Throttle + current->Throttle) * dt;
            brakeArea += 0.5 * (previous->Brake + current->Brake) * dt;
            report.SteeringPeakAbs = std::max(report.SteeringPeakAbs, std::abs(current->Steering));
            if (previous->Throttle > 0.1 && previous->Brake > 0.1)
                report.SimultaneousPedalSeconds += dt;
            if (!previous->Focused) report.FocusLostSeconds += dt;
            if (previous->MenuOpen) report.MenuOpenSeconds += dt;
            if (previous->ActiveDevice != current->ActiveDevice) ++report.DeviceChanges;
            if (previous->ProfileRevision != current->ProfileRevision) ++report.ProfileChanges;
        }
        report.SteeringMeanAbs = steerArea / report.DurationSeconds;
        report.ThrottleMean = throttleArea / report.DurationSeconds;
        report.BrakeMean = brakeArea / report.DurationSeconds;
        report.ClockContinuous = clockContinuous;
        report.Valid = Finite(report.SteeringMeanAbs) && Finite(report.ThrottleMean) &&
                       Finite(report.BrakeMean) && Finite(report.SimultaneousPedalSeconds);
        return report;
    }

    [[nodiscard]] std::size_t Size() const noexcept { return Count_; }
    [[nodiscard]] std::uint64_t Total() const noexcept { return Total_; }
    [[nodiscard]] std::uint64_t Rejected() const noexcept { return Rejected_; }

private:
    std::array<ControlTraceFrame, ControlTraceCapacity> Frames_{};
    std::size_t Count_ = 0;
    std::size_t Next_ = 0;
    std::uint64_t Total_ = 0;
    std::uint64_t Rejected_ = 0;
    double LastClock_ = -1.0;
};

} // namespace latebrake::controls
