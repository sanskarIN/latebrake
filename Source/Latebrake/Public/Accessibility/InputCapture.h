#pragma once

#include "Accessibility/BindingMap.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace latebrake::accessibility
{
enum class CaptureState : std::uint8_t
{
    Idle,
    WaitingForNeutral,
    Listening,
    Captured,
    TimedOut,
    Rejected,
};

enum class CaptureRejectReason : std::uint8_t
{
    None,
    InvalidSignal,
    ReservedSignal,
    WrongDevice,
    Noise,
    Duplicate,
};

struct CaptureConfig final
{
    InputDeviceKind device = InputDeviceKind::Unknown;
    BindingContext context = BindingContext::Driving;
    ControlAction action = ControlAction::None;
    double startSeconds = 0.0;
    double timeoutSeconds = 8.0;
    double axisNeutralThreshold = 0.12;
    double axisCaptureThreshold = 0.55;
    bool allowButtons = true;
    bool allowAxes = true;

    bool Valid() const noexcept
    {
        return device != InputDeviceKind::Unknown &&
               action != ControlAction::None &&
               action != ControlAction::Count &&
               std::isfinite(startSeconds) &&
               startSeconds >= 0.0 &&
               std::isfinite(timeoutSeconds) &&
               timeoutSeconds >= 1.0 &&
               timeoutSeconds <= 30.0 &&
               std::isfinite(axisNeutralThreshold) &&
               axisNeutralThreshold >= 0.0 &&
               axisNeutralThreshold < 0.5 &&
               std::isfinite(axisCaptureThreshold) &&
               axisCaptureThreshold > axisNeutralThreshold &&
               axisCaptureThreshold <= 1.0 &&
               (allowButtons || allowAxes);
    }
};

struct CaptureObservation final
{
    SignalId signal{};
    double analog = 0.0;
    bool pressed = false;
    double timestampSeconds = 0.0;

    bool Valid() const noexcept
    {
        return signal.Valid() &&
               std::isfinite(analog) &&
               analog >= -1.0 &&
               analog <= 1.0 &&
               std::isfinite(timestampSeconds) &&
               timestampSeconds >= 0.0;
    }
};

struct CaptureResult final
{
    CaptureState state = CaptureState::Idle;
    CaptureRejectReason reject = CaptureRejectReason::None;
    ControlBinding binding{};
    BindingConflict conflict{};
    bool completed = false;
    bool accepted = false;
};

class RebindingCapture final
{
public:
    bool Begin(CaptureConfig config, const BindingMap* existing = nullptr) noexcept
    {
        Reset();
        if (!config.Valid())
        {
            state_ = CaptureState::Rejected;
            reject_ = CaptureRejectReason::InvalidSignal;
            return false;
        }
        config_ = config;
        existing_ = existing;
        state_ = config.allowAxes
            ? CaptureState::WaitingForNeutral
            : CaptureState::Listening;
        lastTimestampSeconds_ = config.startSeconds;
        return true;
    }

    void Reset() noexcept
    {
        config_ = {};
        state_ = CaptureState::Idle;
        reject_ = CaptureRejectReason::None;
        captured_ = {};
        conflict_ = {};
        lastTimestampSeconds_ = 0.0;
        existing_ = nullptr;
        neutralObserved_ = false;
    }

    CaptureResult Observe(const CaptureObservation& observation) noexcept
    {
        if (Terminal())
        {
            return Result();
        }
        if (state_ == CaptureState::Idle || !observation.Valid())
        {
            return Result();
        }
        if (observation.timestampSeconds < lastTimestampSeconds_)
        {
            return Result();
        }
        lastTimestampSeconds_ = observation.timestampSeconds;
        if (observation.timestampSeconds - config_.startSeconds >= config_.timeoutSeconds)
        {
            state_ = CaptureState::TimedOut;
            return Result();
        }
        if (observation.signal.device != config_.device)
        {
            return Result();
        }

        if (observation.signal.kind == InputSignalKind::Axis)
        {
            if (!config_.allowAxes)
            {
                return Result();
            }
            const double magnitude = std::abs(observation.analog);
            if (!neutralObserved_)
            {
                if (magnitude <= config_.axisNeutralThreshold)
                {
                    neutralObserved_ = true;
                    state_ = CaptureState::Listening;
                }
                return Result();
            }
            if (magnitude < config_.axisCaptureThreshold)
            {
                return Result();
            }
            ControlBinding candidate{
                config_.action,
                config_.context,
                observation.signal,
                observation.analog < 0.0,
                1.0,
            };
            return Accept(candidate);
        }

        if (!config_.allowButtons || !observation.pressed)
        {
            return Result();
        }
        ControlBinding candidate{
            config_.action,
            config_.context,
            observation.signal,
            false,
            1.0,
        };
        return Accept(candidate);
    }

    CaptureResult Tick(double nowSeconds) noexcept
    {
        if (!Terminal() &&
            state_ != CaptureState::Idle &&
            std::isfinite(nowSeconds) &&
            nowSeconds >= lastTimestampSeconds_)
        {
            lastTimestampSeconds_ = nowSeconds;
            if (nowSeconds - config_.startSeconds >= config_.timeoutSeconds)
            {
                state_ = CaptureState::TimedOut;
            }
        }
        return Result();
    }

    CaptureState State() const noexcept { return state_; }
    bool Terminal() const noexcept
    {
        return state_ == CaptureState::Captured ||
               state_ == CaptureState::TimedOut ||
               state_ == CaptureState::Rejected;
    }

    CaptureResult Result() const noexcept
    {
        CaptureResult result;
        result.state = state_;
        result.reject = reject_;
        result.binding = captured_;
        result.conflict = conflict_;
        result.completed = Terminal();
        result.accepted = state_ == CaptureState::Captured;
        return result;
    }

private:
    CaptureResult Accept(const ControlBinding& candidate) noexcept
    {
        if (!candidate.Valid())
        {
            state_ = CaptureState::Rejected;
            reject_ = CaptureRejectReason::InvalidSignal;
            return Result();
        }
        if (IsReservedSignal(candidate.signal))
        {
            state_ = CaptureState::Rejected;
            reject_ = CaptureRejectReason::ReservedSignal;
            return Result();
        }
        if (existing_)
        {
            conflict_ = existing_->ValidateCandidate(candidate);
            if (conflict_.HasConflict())
            {
                state_ = CaptureState::Rejected;
                reject_ = CaptureRejectReason::Duplicate;
                return Result();
            }
        }
        captured_ = candidate;
        state_ = CaptureState::Captured;
        return Result();
    }

    CaptureConfig config_{};
    CaptureState state_ = CaptureState::Idle;
    CaptureRejectReason reject_ = CaptureRejectReason::None;
    ControlBinding captured_{};
    BindingConflict conflict_{};
    double lastTimestampSeconds_ = 0.0;
    const BindingMap* existing_ = nullptr;
    bool neutralObserved_ = false;
};
} // namespace latebrake::accessibility
