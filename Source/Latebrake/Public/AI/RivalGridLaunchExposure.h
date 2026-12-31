#pragma once

#include "AI/RivalLocalHeadway.h"
#include "Racing/RaceStartLights.h"

namespace latebrake
{
enum class GridLaunchPhase
{
    Legacy, Unavailable, AwaitingGrid, Observing, Parallel, Metered, ClearDwell, Handback
};

struct RivalGridLaunchSample final
{
    RivalLocalHeadwaySample Motion{};
    std::uint64_t WorldFrame = 0;
    std::uint64_t SessionRevision = 0;
    std::uint64_t RivalPlacement = 0;
    std::uint64_t PlayerPlacement = 0;
    double AuthoritativeElapsedSeconds = 0.0;
    RaceStartPhase StartPhase = RaceStartPhase::Three;
    bool MeasuredLocalPair = false;
    bool AtFirstUnverifiedGate = false;
    bool HigherPriorityTactics = false;
};

struct RivalGridLaunchDecision final
{
    PilotCommand Command{};
    GridLaunchPhase Phase = GridLaunchPhase::Unavailable;
    double PositiveThrottleCeiling = 1.0;
    double ForecastOverlapSeconds = 0.0;
};

// First straight, post-green, actual two grid slots only. No authority over
// player, steering, brakes, placement, countdown, checkpoint or finish.
class RivalGridLaunchExposure final
{
public:
    static constexpr double LatestGridAnchorSeconds = 0.48;
    static constexpr double LaunchWindowSeconds = 1.65;
    static constexpr double HorizonSeconds = 0.90;
    static constexpr double ConfirmConflictSeconds = 0.09;
    static constexpr double ConfirmClearSeconds = 0.16;

    void Reset() noexcept;
    RivalGridLaunchDecision Apply(PilotCommand command, const RivalGridLaunchSample& sample) noexcept;

private:
    void DropAnchor() noexcept;
    bool HasSameEpoch(const RivalGridLaunchSample& sample) const noexcept;
    void Remember(const RivalGridLaunchSample& sample) noexcept;

    RivalGridLaunchSample Prior{};
    double ConflictDwell = 0.0;
    double ClearDwell = 0.0;
    double Ceiling = 1.0;
    bool HasGridAnchor = false;
    bool HasObservation = false;
    bool HasMetered = false;
};
} // namespace latebrake
