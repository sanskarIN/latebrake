#pragma once

#include "AI/RivalLocalHeadway.h"

namespace latebrake
{
enum class PitBerthPhase
{
    Legacy, Unavailable, Clear, ObservingIngress, Incoming, Parked, Clearing
};

struct RivalPitBerthFrame final
{
    RivalLocalHeadwaySample Motion{};
    std::uint64_t WorldFrame = 0;
    std::uint64_t RivalPlacement = 0;
    std::uint64_t PlayerPlacement = 0;
    bool MeasuredPavedPair = false;
};

struct RivalPitBerthObservation final
{
    PitBerthPhase Phase = PitBerthPhase::Unavailable;
    double BayAlongCm = 0.0;
    double BaySideCm = 0.0;
    double RivalAlongCm = 0.0;
    double RivalForwardCmS = 0.0;

    bool ReservesBerth() const noexcept
    {
        return Phase == PitBerthPhase::Incoming || Phase == PitBerthPhase::Parked ||
            Phase == PitBerthPhase::Clearing;
    }
};

// Read-only real service-bay observation. Does not read a button, infer
// official service eligibility, or add a separate physical pit lane.
class RivalPitBerthEvidence final
{
public:
    static constexpr double MinimumIngressSeconds = 0.10;
    static constexpr double MinimumParkSeconds = 0.14;
    static constexpr double MeasuredClearSeconds = 0.17;
    void Reset() noexcept;
    RivalPitBerthObservation Observe(const RivalPitBerthFrame& frame) noexcept;

private:
    void Drop() noexcept;
    RivalPitBerthFrame Prior{};
    bool HasPrior = false;
    PitBerthPhase State = PitBerthPhase::Clear;
    double IngressSeconds = 0.0;
    double ParkSeconds = 0.0;
    double ClearSeconds = 0.0;
};
} // namespace latebrake
