#pragma once

#include "AI/RivalLocalHeadway.h"
#include "AI/SingleRivalRecoverySelection.h"

namespace latebrake
{
enum class RecoveryCorridorPhase
{
    Legacy, Inactive, Reacquiring, Holding, WaitingForClearance, Returning, BrakeAuthority, Released
};

struct RivalRecoveryCorridorSample final
{
    RivalLocalHeadwaySample Motion{};
    std::uint64_t WorldFrame = 0;
    std::uint64_t OwnPlacement = 0;
    std::uint64_t PlayerPlacement = 0;
    bool Grounded = false;
    bool FreshPlayer = false;
    bool HigherPriority = false;
};

struct RivalRecoveryCorridorDecision final
{
    PilotCommand Command{};
    RecoveryCorridorPhase Phase = RecoveryCorridorPhase::Inactive;
    double TargetLaneCm = 0.0;
    double PositiveThrottleCeiling = 1.0;
};

// Remembers an existing verified *lateral* recovery. Holds that measured
// corridor until steering back to the center can be separately qualified.
class RivalRecoveryCorridorHandoff final
{
public:
    static constexpr double ClearDwellSeconds = 0.24;
    static constexpr double MaximumSeconds = 1.65;
    static constexpr double MaximumTravelCm = 1450.0;
    static constexpr double MaximumSteering = 0.34;

    void Reset() noexcept;
    bool OwnsPlacement() const noexcept { return Gate >= 0; }
    void OnVerifiedLateralPlacement(int gate, const SingleRivalRecoverySelection& selected,
        bool accepted, std::uint64_t frame, std::uint64_t ownPlacement,
        std::uint64_t player, std::uint64_t playerPlacement) noexcept;
    RivalRecoveryCorridorDecision Apply(PilotCommand command,
        const RivalRecoveryCorridorSample& sample) noexcept;

private:
    int Gate = -1;
    std::uint64_t LastFrame = 0;
    std::uint64_t OwnPlacement = 0;
    std::uint64_t Player = 0;
    std::uint64_t PlayerPlacement = 0;
    CircuitPose Landing{};
    CircuitPoint PriorRival{};
    CircuitPoint PriorPlayer{};
    CircuitPoint PriorRivalVelocity{};
    CircuitPoint PriorPlayerVelocity{};
    bool Acquired = false;
    bool Returning = false;
    double Elapsed = 0.0;
    double ClearTime = 0.0;
    double TargetLane = 0.0;
};
} // namespace latebrake
