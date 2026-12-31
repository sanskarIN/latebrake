#pragma once

#include "Vehicles/ArcadeCollisionDamage.h"
#include "Vehicles/ChassisGroundContactTraction.h"

#include <cstdint>

namespace latebrake
{
struct SimulationImpactRecoverySample final
{
    ChassisGroundContactSample Contact{};
    std::uint64_t ContactEpoch = 0;
    double LongitudinalCmPerSecond = 0.0;
    double LateralCmPerSecond = 0.0;
    double YawRadiansPerSecond = 0.0;
    double RequestedThrottle = 0.0; // raw, not a smoothed or synthesized release
};

enum class SimulationImpactRecoveryPhase
{
    Available,
    ImpactHold,
    Settling,
    AwaitingNeutral,
    HandbackConfirmed
};

struct SimulationImpactRecoveryOutput final
{
    SimulationImpactRecoveryPhase Phase = SimulationImpactRecoveryPhase::Available;
    bool AllowsPropulsion = true;
    double LiveHoldSeconds = 0.0;
    double SettledSeconds = 0.0;
    double NeutralSeconds = 0.0;
};

// This is a post-impact drive interlock, not a structural damage simulation,
// sensor fusion claim or automatic brake. The live pawn owns collision
// identity and eligible race-frame gating before supplying real impulses.
class SimulationImpactRecovery final
{
public:
    bool ObserveImpact(ArcadeImpactSample impact) noexcept;
    SimulationImpactRecoveryOutput Advance(
        const SimulationImpactRecoverySample& input) noexcept;
    void Suspend() noexcept; // interrupt measurements, do not clear pending handback
    void Reset() noexcept; // new race identity, not a recovery teleport
    bool IsPending() const noexcept { return Pending; }

private:
    bool Pending = false;
    bool HasKinematics = false;
    bool LastSupportStable = false;
    bool LastNeutral = false;
    std::uint64_t LastEpoch = 0;
    unsigned LastMask = 0;
    double PriorLongitudinal = 0.0;
    double PriorLateral = 0.0;
    double PriorYaw = 0.0;
    double LiveHold = 0.0;
    double Settled = 0.0;
    double Neutral = 0.0;
    double ContactCooldown = 0.0;
};
} // namespace latebrake
