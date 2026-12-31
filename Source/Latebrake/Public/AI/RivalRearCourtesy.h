#pragma once

#include "AI/RivalStraightPassAssist.h"

#include <cstdint>

namespace latebrake
{
enum class RivalRearCourtesyPhase
{
    Idle,
    Qualifying,
    Holding,
    Returning,
    WaitingForClearance,
    Retired
};

struct RivalRearCourtesySample final
{
    RivalPassSample Motion{};
    std::uint64_t PlayerActor = 0;
    std::uint64_t PlayerPlacement = 0;
    double PlayerHeadingDegrees = 0.0;
    bool Simulation = false;
    bool Grounded = false;
    bool FreshTraffic = false;
    bool HigherPriorityManeuver = false;
};

struct RivalRearCourtesyDecision final
{
    PilotCommand Command{};
    RivalRearCourtesyPhase Phase = RivalRearCourtesyPhase::Idle;
    double LaneTargetCm = 0.0;
};

class RivalRearCourtesy final
{
public:
    static constexpr double EntryDwellSeconds = 0.18;
    static constexpr double ClearDwellSeconds = 0.24;
    static constexpr double MaximumMovingSeconds = 3.6;
    static constexpr double LaneOffsetCm = 440.0;

    void Reset() noexcept;
    bool OwnsLane() const noexcept;
    RivalRearCourtesyDecision Apply(PilotCommand upstream,
        const RivalRearCourtesySample& sample) noexcept;

private:
    void ClearProgress() noexcept;
    int Gate = -1;
    std::uint64_t Actor = 0;
    std::uint64_t Placement = 0;
    RivalRearCourtesyPhase Phase = RivalRearCourtesyPhase::Idle;
    double Side = 0.0;
    double EntrySeconds = 0.0;
    double ClearSeconds = 0.0;
    double MovingSeconds = 0.0;
};
} // namespace latebrake
