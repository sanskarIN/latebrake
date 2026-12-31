#pragma once

#include "AI/RivalLocalHeadway.h"

namespace latebrake
{
enum class RivalObstructionPhase
{
    Legacy,
    Unsupported,
    Monitoring,
    Blocking,
    ConfirmingClear,
    Releasing
};

struct RivalObstructionSample final
{
    RivalLocalHeadwaySample Motion{};
    std::uint64_t Placement = 0;
    bool FreshEligibleTraffic = false;
    bool MeasuredTrafficBrake = false;
};

struct RivalObstructionDecision final
{
    RivalObstructionPhase Phase = RivalObstructionPhase::Unsupported;
    unsigned Episodes = 0;
    double RecoveryThrottleCeiling = 1.0;
};

// Optional single-rival racecraft memory. The caller owns physical timing,
// braking, actor identity, route progression and the legal recovery path.
class RivalObstructionHistory final
{
public:
    static constexpr double BlockConfirmationSeconds = 0.60;
    static constexpr double MinimumEpisodeSeconds = 0.12;
    static constexpr double EpisodeSeparatingSeconds = 0.10;
    static constexpr double ClearConfirmationSeconds = 0.40;
    static constexpr double RecoveryThrottleSeconds = 0.85;

    void Reset() noexcept;
    RivalObstructionDecision Observe(const RivalObstructionSample& sample) noexcept;

    // The observation interval just ended must be from the same actor,
    // placement, directed slab and sequence. This never grants gate credit.
    bool ExcludesStallOrNewPass(int gate, std::uint64_t actor,
        std::uint64_t placement, std::uint64_t lastFrame) const noexcept;

    PilotCommand ApplyHandback(PilotCommand current) const noexcept;

private:
    void ClearEvidence() noexcept;
    void DiscardContact() noexcept;
    RivalObstructionDecision Current() const noexcept;

    int Gate = -1;
    std::uint64_t Actor = 0;
    std::uint64_t Placement = 0;
    std::uint64_t LastFrame = 0;
    CircuitPoint LastRival{};
    CircuitPoint LastLeader{};
    CircuitPoint LastRivalVelocity{};
    CircuitPoint LastLeaderVelocity{};
    bool HasMotion = false;

    RivalObstructionPhase Phase = RivalObstructionPhase::Unsupported;
    double BlockedRun = 0.0;
    double ClearRun = 0.0;
    double EpisodeAge = 0.0;
    double UncertainRun = 0.0;
    double HandbackTime = 0.0;
    unsigned Episodes = 0;
    bool CountedRun = false;
};
} // namespace latebrake
