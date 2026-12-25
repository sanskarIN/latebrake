#include "AI/RivalHandlingBridge.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
void RivalHandlingBridge::ClearEvidence() noexcept
{
    Driver = 0;
    Placement = 0;
    HeldSeconds = 0.0;
    FollowingFrames = 0;
}

void RivalHandlingBridge::Reset() noexcept
{
    ClearEvidence();
    LastFrame = 0;
}

RivalHandlingTransition RivalHandlingBridge::Observe(
    const RivalHandlingSample& sample) noexcept
{
    using Result = RivalHandlingTransition;
    if (!sample.Frame || sample.Frame <= LastFrame)
    {
        // Reject a repeated or dead producer without lowering the high
        // watermark and allowing the next stale sample to act.
        ClearEvidence();
        return Result::KeepCurrent;
    }
    const bool contiguous = LastFrame != 0 && sample.Frame - LastFrame == 1;
    LastFrame = sample.Frame;
    if (!sample.QualifiedLocalDriver || !sample.LocalDriver ||
        !std::isfinite(sample.FrameSeconds) || sample.FrameSeconds <= 0.0 ||
        sample.FrameSeconds > MaximumFrameSeconds)
    {
        ClearEvidence();
        return Result::KeepCurrent;
    }

    if (!sample.DriverSelectedSimulation)
    {
        // Explicit Arcade must take effect promptly. Never fall back to
        // Arcade merely because visibility/qualification was lost.
        ClearEvidence();
        return sample.RivalInSimulation ? Result::ReturnToArcade : Result::KeepCurrent;
    }

    if (sample.RivalInSimulation)
    {
        ClearEvidence();
        return Result::KeepCurrent;
    }

    if (!contiguous || Driver != sample.LocalDriver ||
        Placement != sample.DriverPlacement)
    {
        ClearEvidence();
        Driver = sample.LocalDriver;
        Placement = sample.DriverPlacement;
        return Result::KeepCurrent;
    }

    // The baseline never counts as elapsed confirmation. Cap counters
    // even if the caller cannot perform its next requested mode switch.
    FollowingFrames = std::min(MinimumFollowingFrames, FollowingFrames + 1);
    HeldSeconds = std::min(SimulationConfirmationSeconds, HeldSeconds + sample.FrameSeconds);
    if (FollowingFrames < MinimumFollowingFrames || HeldSeconds < SimulationConfirmationSeconds)
    {
        return Result::KeepCurrent;
    }
    ClearEvidence();
    return Result::EnterSimulation;
}
} // namespace latebrake
