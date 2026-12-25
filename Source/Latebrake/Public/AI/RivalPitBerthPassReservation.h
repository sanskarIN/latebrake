#pragma once

#include "AI/RivalPitBerthEvidence.h"
#include "AI/RivalStraightPassAssist.h"

namespace latebrake
{
enum class PitBerthPassDirective
{
    Unmodified,
    DeclineNew,
    HoldCommitted,
    ReturnToCenter
};

struct RivalPitBerthPassDecision final
{
    RivalPassOutput Output{};
    PitBerthPassDirective Directive = PitBerthPassDirective::Unmodified;
    RivalPitBerthObservation Observation{};
};

class RivalPitBerthPassReservation final
{
public:
    static constexpr double CenterClearSeconds = 0.18;
    void Reset() noexcept;
    RivalPitBerthPassDecision Apply(PilotCommand route, RivalPassOutput proposed,
                                   const RivalPitBerthFrame& frame, bool previouslyPassing) noexcept;

private:
    RivalPitBerthEvidence Evidence;
    double CenterContinuity = 0.0;
    std::uint64_t PriorWorldFrame = 0;
    std::uint64_t PriorRivalPlacement = 0;
    std::uint64_t PriorPlayerPlacement = 0;
    std::uint64_t PriorActor = 0;
    int PriorGate = -1;
};
} // namespace latebrake
