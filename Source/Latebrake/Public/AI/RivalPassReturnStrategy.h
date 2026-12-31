#pragma once

#include "AI/RivalStraightPassAssist.h"

namespace latebrake
{
// A bounded return to the original straight, for the one physical
// Simulation rival and only after an already authorized passing assist.
// There is no lap progress, scoring, route mutation or collision guarantee.
enum class RivalPassReturnPhase
{
    Legacy,
    ObservingPass,
    HoldingLane,
    Returning,
    Aborted,
    Completed
};

struct RivalPassReturnSample final
{
    RivalPassSample Motion{};
    bool Simulation = false;
};

struct RivalPassReturnDecision final
{
    RivalPassOutput Output{};
    RivalPassReturnPhase Phase = RivalPassReturnPhase::Legacy;
};

class RivalPassReturnStrategy final
{
public:
    static constexpr double MinimumClearSeconds = .25;
    static constexpr double MaximumHoldSeconds = 1.20;
    static constexpr double MaximumReturnSeconds = 2.20;
    static constexpr double ReturnRateCmPerSecond = 220.0;

    void Reset() noexcept;
    void Cancel() noexcept;
    RivalPassReturnDecision Apply(PilotCommand route, RivalPassOutput pass,
        const RivalPassReturnSample& sample) noexcept;

private:
    int Gate = -1;
    RivalPassReturnPhase Phase = RivalPassReturnPhase::Legacy;
    double CommittedLane = 0.0;
    double TargetLane = 0.0;
    double ClearSeconds = 0.0;
    double PhaseSeconds = 0.0;
    double ReturnSeconds = 0.0;
};
} // namespace latebrake
