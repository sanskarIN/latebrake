#pragma once

#include "AI/RivalLocalHeadway.h"

namespace latebrake
{
struct OncomingRoadPair final
{
    bool Available = false;
    bool Opposing = false;
    bool PredictedConflict = false;
    double RivalAlongCm = 0.0;
    double RivalLaneCm = 0.0;
    double PlayerAheadCm = 0.0;
    double PlayerLaneCm = 0.0;
    double RelativeForwardCmS = 0.0;
    double FirstContactSeconds = 0.0;
};

enum class OncomingCorridorStatus
{
    Unsupported, OutsideRoad, Barrier, ProjectedActorContact, Clear
};

struct OncomingCorridorCandidate final
{
    OncomingCorridorStatus Status = OncomingCorridorStatus::Unsupported;
    CircuitPoint SteeringAim{};
    double LaneCm = 0.0;
    double ForecastMarginCm = 0.0;
    bool Available() const noexcept { return Status == OncomingCorridorStatus::Clear; }
};

inline constexpr double OncomingLaneOffsetCm = 435.0;
inline constexpr double OncomingFullLookaheadSeconds = 1.85;
OncomingRoadPair DescribeOncomingRoadPair(const RivalLocalHeadwaySample& sample) noexcept;
OncomingCorridorCandidate ScreenOncomingCorridor(const RivalLocalHeadwaySample& sample,
    double laneCm) noexcept;
OncomingCorridorCandidate ChooseOncomingCorridor(const RivalLocalHeadwaySample& sample,
    const OncomingRoadPair& pair) noexcept;
} // namespace latebrake
