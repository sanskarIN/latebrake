#pragma once

#include "AI/RivalLocalHeadway.h"

#include <array>

namespace latebrake
{
enum class LeaderDecelerationState
{
    Legacy, Unavailable, Baseline, SteadyLeader, Forming, Confirmed
};

struct RivalLeaderDecelerationSample final
{
    RivalLocalHeadwaySample Motion{};
    std::uint64_t WorldFrame = 0;
    std::uint64_t RivalPlacement = 0;
    std::uint64_t LeaderPlacement = 0;
    bool PhysicallyObservedPair = false;
    bool HigherPriority = false;
};

struct RivalLeaderDeceleration final
{
    LeaderDecelerationState State = LeaderDecelerationState::Unavailable;
    double BumperGapCm = 0.0;
    double RivalForwardCmS = 0.0;
    double LeaderForwardCmS = 0.0;
    double MeasuredDecelerationCmS2 = 0.0;
    double ObservedSeconds = 0.0;
    bool HasQualifiedLane() const noexcept
    {
        return State == LeaderDecelerationState::SteadyLeader ||
            State == LeaderDecelerationState::Forming || State == LeaderDecelerationState::Confirmed;
    }
};

// Filters actual forward velocities of the same visible physical leader.
// No player command, rate intent prediction, or throttle effects here.
class RivalLeaderDecelerationEvidence final
{
public:
    static constexpr double MinimumEvidenceSeconds = 0.11;
    static constexpr unsigned MinimumEvidenceFrames = 3;

    void Reset() noexcept;
    RivalLeaderDeceleration Observe(const RivalLeaderDecelerationSample& sample) noexcept;

private:
    void ClearDrop() noexcept;
    void AddDrop(double seconds, double delta, double rate) noexcept;
    bool SameMotionEpoch(const RivalLeaderDecelerationSample& sample) const noexcept;
    RivalLeaderDecelerationSample Previous{};
    bool HasMotion = false;
    double PriorLeaderSpeed = 0.0;
    double DropWindowSeconds = 0.0;
    double DropCmS = 0.0;
    double MinimumDropRate = 0.0;
    double MaxDropRate = 0.0;
    struct DropInterval final
    {
        double Seconds = 0.0;
        double Delta = 0.0;
        double Rate = 0.0;
    };
    std::array<DropInterval, 48> DropHistory{};
    unsigned Oldest = 0;
    unsigned ConsistentFrames = 0;
};
} // namespace latebrake
