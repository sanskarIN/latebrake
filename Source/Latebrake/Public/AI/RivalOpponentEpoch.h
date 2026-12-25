#pragma once

#include <cstdint>

namespace latebrake
{
enum class OpponentEpochStatus
{
    Legacy,
    Unavailable,
    Acquiring,
    ActorChanged,
    PlacementChanged,
    StaleFrame,
    Ready
};

struct OpponentEpochSample final
{
    std::uint64_t Actor = 0;
    std::uint64_t PlacementRevision = 0;
    std::uint64_t Frame = 0;
    double FrameSeconds = 0.0;
    bool Simulation = false;
    bool PlayerReady = false;
};

struct OpponentEpochDecision final
{
    OpponentEpochStatus Status = OpponentEpochStatus::Unavailable;
    bool AllowOptionalTraffic = false;
    bool ResetTrafficMemory = false;
    unsigned ObservedFrames = 0;
    double ObservedSeconds = 0.0;
};

// Local, Simulation-only continuity for tactical history about the player.
// It owns no race session/restart authority and never qualifies gate credit.
class RivalOpponentEpoch final
{
public:
    static constexpr double AcquireSeconds = 0.18;
    static constexpr unsigned MinimumFrames = 3;

    void Reset() noexcept;
    OpponentEpochDecision Observe(const OpponentEpochSample& sample) noexcept;

private:
    void ClearObservation() noexcept;

    std::uint64_t Actor = 0;
    std::uint64_t PlacementRevision = 0;
    std::uint64_t LastFrame = 0;
    unsigned ObservedFrames = 0;
    double ObservedSeconds = 0.0;
    bool HasObservation = false;
};
} // namespace latebrake
