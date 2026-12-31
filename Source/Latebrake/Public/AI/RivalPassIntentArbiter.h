#pragma once

#include "AI/RivalLocalHeadway.h"
#include "AI/RivalStraightPassAssist.h"

#include <cstdint>

namespace latebrake
{
// Optional arbitration of the physical Simulation rival's existing proposal;
// never a request to start a pass or an inference of hidden player inputs.
enum class PassIntentDisposition
{
    Legacy,
    Unavailable,
    Observing,
    Clear,
    Veto,
    Abort
};

struct RivalPassIntentDecision final
{
    RivalPassOutput Output{};
    PassIntentDisposition Disposition = PassIntentDisposition::Legacy;
};

class RivalPassIntentArbiter final
{
public:
    void Reset() noexcept;
    RivalPassIntentDecision Apply(PilotCommand route, RivalPassOutput proposal,
        const RivalLocalHeadwaySample& actual, bool previouslyCommitted) noexcept;

private:
    int Gate = -1;
    std::uint64_t Actor = 0;
    std::uint64_t Sequence = 0;
    double PriorSide = 0.0;
    double PriorAlong = 0.0;
    double PriorLateral = 0.0;
    double PriorForward = 0.0;
    double FilteredAcceleration = 0.0;
    double EvidenceSeconds = 0.0;
    bool HasPrior = false;
};
} // namespace latebrake
