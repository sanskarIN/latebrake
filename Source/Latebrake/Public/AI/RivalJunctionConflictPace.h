#pragma once

#include "AI/RivalLocalHeadway.h"

namespace latebrake
{
enum class JunctionConflictPhase
{
    Legacy, Unavailable, Observing, Clear, SoftYield, ClearDwell, Handback
};

struct RivalJunctionConflictSample final
{
    RivalLocalHeadwaySample Motion{};
    std::uint64_t PlayerPlacement = 0;
    bool QualifiedPhysicalPair = false;
    bool HigherPriorityManeuver = false;
};

struct RivalJunctionConflictDecision final
{
    PilotCommand Command{};
    JunctionConflictPhase Phase = JunctionConflictPhase::Unavailable;
    double FirstConflictSeconds = 0.0;
    double ThrottleCeiling = 1.0;
};

class RivalJunctionConflictPace final
{
public:
    static constexpr double ForecastSeconds = 1.45;
    static constexpr double EntrySeconds = 0.10;
    static constexpr double ClearSeconds = 0.18;
    static constexpr double ReleasePerSecond = 1.85;

    void Reset() noexcept;
    RivalJunctionConflictDecision Apply(PilotCommand command,
        const RivalJunctionConflictSample& sample) noexcept;

private:
    void DiscardEvidence() noexcept;
    int Gate = -1;
    std::uint64_t Actor = 0;
    std::uint64_t Placement = 0;
    std::uint64_t Sequence = 0;
    bool HasBaseline = false;
    bool HasYielded = false;
    double SeenConflict = 0.0;
    double SeenClear = 0.0;
    double Ceiling = 1.0;
    CircuitPoint LastRival{};
    CircuitPoint LastPlayer{};
    CircuitPoint LastRivalVelocity{};
    CircuitPoint LastPlayerVelocity{};
};
} // namespace latebrake
