#pragma once

#include "AI/RivalLocalHeadway.h"

#include <cstdint>

namespace latebrake
{
enum class PitMergeStatus
{
    Legacy,
    Unavailable,
    OtherCorridor,
    Clear,
    ObservingBay,
    WatchingExit,
    Yielding
};

struct RivalPitMergeDecision final
{
    PilotCommand Command{};
    PitMergeStatus Status = PitMergeStatus::Unavailable;
    double FirstOverlapSeconds = -1.0;
    double ThrottleCeiling = 1.0;
    double ObservedBaySeconds = 0.0;
    double ExitEvidenceSeconds = 0.0;
};

// Advisory Simulation throttle only for a measured player leaving the
// actual authored service bay. Not a pit lane plan or maintenance service.
class RivalPitMergeCourtesy final
{
public:
    void Reset() noexcept;
    RivalPitMergeDecision Apply(PilotCommand command,
        const RivalLocalHeadwaySample& sample) noexcept;

private:
    int Gate = -1;
    std::uint64_t Actor = 0;
    std::uint64_t Sequence = 0;
    double ObservedBaySeconds = 0.0;
    double ExitEvidenceSeconds = 0.0;
    CircuitPoint PreviousPlayerPosition{};
    CircuitPoint PreviousPlayerVelocity{};
    bool SeenInBay = false;
    bool HasPreviousPlayer = false;
};
} // namespace latebrake
