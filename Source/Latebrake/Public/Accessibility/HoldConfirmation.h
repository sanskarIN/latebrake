#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace latebrake::accessibility
{
enum class HoldConfirmationState : std::uint8_t
{
    Idle,
    Holding,
    Ready,
    Cancelled,
};

struct HoldConfirmationResult final
{
    HoldConfirmationState state = HoldConfirmationState::Idle;
    double progress = 0.0;
    bool confirmed = false;
};

class HoldConfirmation final
{
public:
    bool Begin(double nowSeconds, double requiredSeconds = 0.75) noexcept
    {
        Reset();
        if (!std::isfinite(nowSeconds) ||
            nowSeconds < 0.0 ||
            !std::isfinite(requiredSeconds) ||
            requiredSeconds < 0.25 ||
            requiredSeconds > 5.0)
        {
            return false;
        }
        startSeconds_ = nowSeconds;
        lastSeconds_ = nowSeconds;
        requiredSeconds_ = requiredSeconds;
        state_ = HoldConfirmationState::Holding;
        return true;
    }

    HoldConfirmationResult Update(
        bool stillHeld,
        double nowSeconds) noexcept
    {
        if (state_ != HoldConfirmationState::Holding)
        {
            return Result();
        }
        if (!std::isfinite(nowSeconds) ||
            nowSeconds < lastSeconds_)
        {
            return Result();
        }
        lastSeconds_ = nowSeconds;
        if (!stillHeld)
        {
            state_ = HoldConfirmationState::Cancelled;
            return Result();
        }
        const double elapsed = nowSeconds - startSeconds_;
        if (elapsed >= requiredSeconds_)
        {
            state_ = HoldConfirmationState::Ready;
        }
        return Result();
    }

    HoldConfirmationResult Result() const noexcept
    {
        double progress = 0.0;
        if (state_ == HoldConfirmationState::Holding ||
            state_ == HoldConfirmationState::Ready)
        {
            progress = requiredSeconds_ > 0.0
                ? std::clamp(
                    (lastSeconds_ - startSeconds_) / requiredSeconds_,
                    0.0,
                    1.0)
                : 0.0;
        }
        return {
            state_,
            progress,
            state_ == HoldConfirmationState::Ready,
        };
    }

    void Reset() noexcept
    {
        state_ = HoldConfirmationState::Idle;
        startSeconds_ = 0.0;
        lastSeconds_ = 0.0;
        requiredSeconds_ = 0.0;
    }

private:
    HoldConfirmationState state_ = HoldConfirmationState::Idle;
    double startSeconds_ = 0.0;
    double lastSeconds_ = 0.0;
    double requiredSeconds_ = 0.0;
};
} // namespace latebrake::accessibility
