#pragma once

#include "Racing/MeasuredLapSplitReference.h"

#include <array>
#include <cstdint>

namespace latebrake
{
enum class LapDebriefStatus : std::uint8_t
{
    Unavailable,
    InconsistentReceipt,
    Complete
};

struct LapDebriefWindow final
{
    int FirstGate = -1;
    int LastGate = -1;
    double DeltaSeconds = 0.0;
};

struct LapDebriefGate final
{
    double IncludedFeeSeconds = 0.0;
    double ExcludingFeeSectorDelta = 0.0;
    double ExcludingFeeCumulativeDelta = 0.0;
};

struct LapDebrief final
{
    LapDebriefStatus Status = LapDebriefStatus::Unavailable;
    int GateCount = 0;
    int LastLeadChangeGate = -1;
    int LeadChanges = 0;
    int FeeAffectedGates = 0;
    double OfficialMeasuredDelta = 0.0;
    double IncludedFeeSeconds = 0.0;
    double ExcludingFeeDelta = 0.0;
    LapDebriefWindow StrongestLoss{};
    LapDebriefWindow StrongestGain{};
    std::array<LapDebriefGate, MeasuredLapMaxGates> Gates{};
};

// Presentation-only projection of the producer's already completed final
// comparison. Fee subtraction does not reconstruct a no-recovery lap.
LapDebrief BuildMeasuredLapDebrief(const MeasuredLapComparison& receipt) noexcept;
} // namespace latebrake
