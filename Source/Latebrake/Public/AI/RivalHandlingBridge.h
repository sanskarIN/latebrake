#pragma once

#include <cstdint>

namespace latebrake
{
enum class RivalHandlingTransition
{
    KeepCurrent,
    EnterSimulation,
    ReturnToArcade
};

struct RivalHandlingSample final
{
    std::uint64_t LocalDriver = 0;
    std::uint64_t DriverPlacement = 0;
    std::uint64_t Frame = 0;
    double FrameSeconds = 0.0;
    bool QualifiedLocalDriver = false;
    bool DriverSelectedSimulation = false;
    bool RivalInSimulation = false;
};

// Qualifies a stable explicit local preset before enabling rival Simulation.
// The actual pawn owns its applied mode; this bridge never owns the clock,
// official checkpoint, controls or driver / opponent identity authority.
class RivalHandlingBridge final
{
public:
    static constexpr double SimulationConfirmationSeconds = 0.18;
    static constexpr unsigned MinimumFollowingFrames = 3;
    static constexpr double MaximumFrameSeconds = 0.10;

    void Reset() noexcept;
    RivalHandlingTransition Observe(const RivalHandlingSample& sample) noexcept;

private:
    void ClearEvidence() noexcept;
    std::uint64_t Driver = 0;
    std::uint64_t Placement = 0;
    std::uint64_t LastFrame = 0;
    double HeldSeconds = 0.0;
    unsigned FollowingFrames = 0;
};
} // namespace latebrake
