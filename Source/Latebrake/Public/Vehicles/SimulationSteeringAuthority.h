#pragma once

#include "Vehicles/ChassisGroundContactTraction.h"

#include <cstdint>

namespace latebrake
{
// Controls authority of the existing yaw actuator only. The chassis has
// no measured wheel loads, wheel angles, front lateral forces or springs.
struct SimulationSteeringFrame final
{
    ChassisGroundContactSample Ground{};
    std::uint64_t ContactEpoch = 0;
    double FrontLoadFraction = 0.5; // measured-motion estimate when qualified
    bool HasLoadEstimate = false;
    double FrontSurfaceGrip = 1.0;
    double FrontThermalGrip = 1.0;
    bool ServiceBrakeRequested = false;
    bool HasFrontBrakeProposal = false;
    int BrakePlanFrontProbes = 0;
    double FrontBrakeCapacityForce = 0.0; // before whole-chassis contact scaling
    double FrontBrakeAppliedForce = 0.0;  // signed, same scale as capacity
};

enum class SimulationSteeringPhase
{
    Unavailable,
    NoFrontSupport,
    BrakeSaturated,
    Reattaching,
    Grounded
};

struct SimulationSteeringAuthorityOutput final
{
    bool Valid = false;
    SimulationSteeringPhase Phase = SimulationSteeringPhase::Unavailable;
    int FrontProbes = 0;
    double FrontBrakeUsage = 0.0;
    double ContactAndGripFraction = 0.0;
    double UnusedBrakeAllowance = 0.0;
    double AvailableAuthority = 0.0; // excludes pre-existing whole-body support scale
    double MeanAuthority = 0.0;
    double EndAuthority = 0.0;
};

class SimulationSteeringAuthority final
{
public:
    void Reset() noexcept;
    void Suspend() noexcept;
    SimulationSteeringAuthorityOutput Advance(const SimulationSteeringFrame& frame) noexcept;
    const SimulationSteeringAuthorityOutput& Readout() const noexcept { return Last; }

private:
    // Lower capacity must apply immediately. A restored capacity may
    // permit only a bounded new authority build across observed frames.
    std::uint64_t Epoch = 0;
    bool HasEpoch = false;
    double LastAuthority = 0.0;
    SimulationSteeringAuthorityOutput Last{};
};
} // namespace latebrake
