#pragma once

#include "AI/RivalOncomingCorridor.h"

namespace latebrake
{
enum class OncomingYieldPhase
{
    Legacy, Unavailable, Observing, Guiding, Waiting, Returning, Retired
};

struct RivalOncomingYieldSample final
{
    RivalLocalHeadwaySample Motion{};
    std::uint64_t WorldFrame = 0;
    std::uint64_t RivalPlacement = 0;
    std::uint64_t PlayerPlacement = 0;
    bool QualifiedGroundedPair = false;
    bool HigherPriority = false;
};

struct RivalOncomingYieldDecision final
{
    PilotCommand Command{};
    OncomingYieldPhase Phase = OncomingYieldPhase::Unavailable;
    double LaneCm = 0.0;
    double PositiveThrottleCeiling = 1.0;
};

class RivalOncomingYield final
{
public:
    static constexpr double ObserveSeconds = 0.10;
    static constexpr double ClearanceSeconds = 0.22;
    static constexpr double MaximumActivitySeconds = 2.85;

    void Reset() noexcept;
    bool OwnsLane() const noexcept;
    RivalOncomingYieldDecision Apply(PilotCommand incoming,
        const RivalOncomingYieldSample& input) noexcept;

private:
    void ClearProgress() noexcept;
    bool SameScope(const RivalOncomingYieldSample& input) const noexcept;

    RivalOncomingYieldSample Prior{};
    bool HasPrior = false;
    OncomingYieldPhase State = OncomingYieldPhase::Observing;
    double CandidateLane = 0.0;
    double TargetLane = 0.0;
    double StartedFromLane = 0.0;
    double PaceWatch = 0.0;
    double CandidateSeconds = 0.0;
    double ClearSeconds = 0.0;
    double ActiveSeconds = 0.0;
};
} // namespace latebrake
