#pragma once

#include "Vehicles/ChassisGroundContactTraction.h"
#include "Vehicles/TractionLimitedPropulsion.h"

#include <cstdint>

namespace latebrake
{
// Observed chassis/rear contact and the already validated final shared
// propulsion allowance. No wheel speed, per-wheel slip or engine sensor.
struct SimulationPowerReapplicationSample final
{
    ChassisGroundContactSample Contact{};
    std::uint64_t ContactEpoch = 0;
    double ForwardCmPerSecond = 0.0;
    double MassKg = 0.0;
    int SelectedGear = 0;
    bool Shifting = false;
    double RequestedForwardForce = 0.0;
    TractionLimitedPropulsionOutput CurrentCap{};
};

enum class SimulationPowerReapplicationPhase
{
    Invalid,
    Bypassed,
    Baseline,
    Steady,
    Recovering
};

struct SimulationPowerReapplicationFrame final
{
    SimulationPowerReapplicationPhase Phase = SimulationPowerReapplicationPhase::Invalid;
    TractionLimitedPropulsionOutput Cap{};
    double EndAvailableAcceleration = 0.0;
};

class SimulationPowerReapplication final
{
public:
    SimulationPowerReapplicationFrame Advance(const SimulationPowerReapplicationSample& sample) noexcept;
    void Suspend() noexcept;

private:
    bool HasEpisode = false;
    bool RestrictedEpisode = false;
    std::uint64_t Epoch = 0;
    unsigned RearMask = 0;
    int Gear = 0;
    int DriveDirection = 0;
    double LastMeasuredSpeed = 0.0;
    double EndAllowance = 0.0;
};
} // namespace latebrake
