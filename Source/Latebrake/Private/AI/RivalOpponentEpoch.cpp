#include "AI/RivalOpponentEpoch.h"

#include "AI/RivalRouteProgress.h"

#include <algorithm>

namespace latebrake
{
void RivalOpponentEpoch::Reset() noexcept
{
    ClearObservation();
    LastFrame = 0;
}

void RivalOpponentEpoch::ClearObservation() noexcept
{
    Actor = 0;
    PlacementRevision = 0;
    HasObservation = false;
    ObservedFrames = 0;
    ObservedSeconds = 0.0;
}

OpponentEpochDecision RivalOpponentEpoch::Observe(
    const OpponentEpochSample& s) noexcept
{
    if (!s.Simulation)
    {
        Reset();
        return {OpponentEpochStatus::Legacy, true, false, 0, 0.0};
    }
    if (s.Frame == 0 || s.Frame <= LastFrame)
    {
        // Do not lower the sequence pin when dropping optional behavior.
        ClearObservation();
        return {OpponentEpochStatus::StaleFrame, false, true, 0, 0.0};
    }
    LastFrame = s.Frame;
    if (!s.PlayerReady || s.Actor == 0 ||
        !RivalRouteProgress::HasQualifiedFrameTime(s.FrameSeconds))
    {
        ClearObservation();
        return {OpponentEpochStatus::Unavailable, false, true, 0, 0.0};
    }

    if (!HasObservation || s.Actor != Actor ||
        s.PlacementRevision != PlacementRevision)
    {
        OpponentEpochStatus reason = OpponentEpochStatus::Acquiring;
        if (HasObservation)
        {
            reason = s.Actor != Actor ? OpponentEpochStatus::ActorChanged :
                OpponentEpochStatus::PlacementChanged;
        }
        Actor = s.Actor;
        PlacementRevision = s.PlacementRevision;
        HasObservation = true;
        ObservedFrames = 1;
        ObservedSeconds = 0.0;
        // First sample after a placement/replacement has no interval;
        // it cannot count time observed under the previous world pose.
        return {reason, false, true, ObservedFrames, ObservedSeconds};
    }

    ObservedFrames = std::min(MinimumFrames, ObservedFrames + 1U);
    ObservedSeconds = std::min(AcquireSeconds, ObservedSeconds + s.FrameSeconds);
    const bool ready = ObservedFrames >= MinimumFrames &&
        ObservedSeconds >= AcquireSeconds - 1.0e-9;
    return {ready ? OpponentEpochStatus::Ready : OpponentEpochStatus::Acquiring,
            ready, false, ObservedFrames, ObservedSeconds};
}
} // namespace latebrake
