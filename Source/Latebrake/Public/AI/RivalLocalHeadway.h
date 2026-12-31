#pragma once

#include "AI/RivalPilot.h"
#include "Track/CircuitLayout.h"

#include <cstdint>

namespace latebrake
{
// An advisory throttle ceiling based on one observed leader ahead of the
// physical Simulation rival. It neither replaces emergency collision
// decisions nor advances route geometry, alters steering, or grants a pass.
enum class LocalHeadwayStatus
{
    LegacyMode,
    BypassPassing,
    Unavailable,
    Stale,
    UnsupportedGeometry,
    Observing,
    Clear,
    Following,
    Releasing
};

struct RivalLocalHeadwaySample
{
    int NextGate = -1;
    CircuitPose Rival{};
    CircuitPose Leader{};
    CircuitPoint RivalVelocity{};
    CircuitPoint LeaderVelocity{};
    double FrameSeconds = 0.0;
    double SafeDeceleration = 0.0;
    std::uint64_t ActorKey = 0;
    std::uint64_t Sequence = 0;
    bool Simulation = false;
    bool Qualified = false;
    bool Passing = false;
};

struct RivalLocalHeadwayDecision
{
    PilotCommand Command{};
    LocalHeadwayStatus Status = LocalHeadwayStatus::Unavailable;
    double BumperGap = 0.0;
    double DesiredGap = 0.0;
    double TargetSpeed = 0.0;
    double ThrottleCeiling = 1.0;
};

class RivalLocalHeadway final
{
public:
    static constexpr unsigned MinimumFreshFrames = 2;
    static constexpr double ReleasePerSecond = 1.60;
    static constexpr double HeadwaySeconds = .90;

    void Reset() noexcept;
    RivalLocalHeadwayDecision Apply(PilotCommand command,
        const RivalLocalHeadwaySample& sample) noexcept;

private:
    int Gate = -1;
    std::uint64_t Actor = 0;
    std::uint64_t Sequence = 0;
    unsigned FreshFrames = 0;
    double Ceiling = 1.0;
};
} // namespace latebrake
