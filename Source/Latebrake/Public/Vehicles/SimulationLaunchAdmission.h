#pragma once

#include "Vehicles/ChassisGroundContactTraction.h"

#include <cstdint>

namespace latebrake
{
struct SimulationLaunchSample final
{
    ChassisGroundContactSample Contact{};
    std::uint64_t PlacementEpoch = 0; // pawn's actual teleport revision
    double ForwardCmPerSecond = 0.0;
    double SidewaysCmPerSecond = 0.0;
    double YawRadiansPerSecond = 0.0;
    bool LiveRaceAuthorized = false;
    bool WantsUnblockedDrive = false;
};

enum class SimulationLaunchPhase
{
    Unavailable,
    AwaitingSupport,
    Settling,
    ReadyParked,
    ReadyRolling,
    Launched
};

struct SimulationLaunchFrame final
{
    SimulationLaunchPhase Phase = SimulationLaunchPhase::Unavailable;
    bool AllowsPropulsion = false;
    double CoherentSeconds = 0.0;
    // A permit identifies a single accepted frame before the first
    // actual motor dispatch. It is neither an impulse nor an achievement.
    std::uint64_t LaunchPermit = 0;
};

class SimulationLaunchAdmission final
{
public:
    SimulationLaunchFrame Advance(const SimulationLaunchSample& s) noexcept;
    bool RecordMotorSubmission(std::uint64_t permit, double signedForce) noexcept;

    // Pause/focus loss breaks observed continuity, not the race identity.
    void Suspend() noexcept;
    // Real race restart arms a fresh launch even if placement ID is reused.
    void Reset() noexcept;

private:
    bool ObservedPlacement = false;
    bool HasLaunched = false;
    std::uint64_t Placement = 0;
    std::uint64_t NextPermit = 0;
    std::uint64_t ArmedPermit = 0;
    unsigned PriorSupport = 0;
    double PriorForward = 0.0;
    double PriorSideways = 0.0;
    double PriorYaw = 0.0;
    double SettledSeconds = 0.0;
};
} // namespace latebrake
