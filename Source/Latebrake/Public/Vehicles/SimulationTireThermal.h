#pragma once

#include "Physics/TireThermalNetworkResearch.h"
#include "Vehicles/SimulationSurfaceResponse.h"

#include <cstdint>

namespace latebrake
{
// Thermal load proxies from actual chassis motion and accepted support.
// The simulated chassis has no wheel-spin, tread temperature, pressure,
// tire force or physical road material sensor.
struct SimulationTireThermalFrame final
{
    double DeltaSeconds = 0.0;
    double PlanarCmPerSecond = 0.0;
    double ForwardCmPerSecond = 0.0;
    double LateralCmPerSecond = 0.0;
    double YawRadPerSecond = 0.0;
    double MassKg = 0.0;
    std::uint64_t ContactEpoch = 0;
    SimulationSurfaceOutput Surface{};
    double AxleOffsetCm = 122.0;
};

struct SimulationTireAxleReadout final
{
    int SupportingProbes = 0;
    double TreadCelsius = 20.0;
    double CarcassCelsius = 20.0;
    double EstimatedScrubWorkJoules = 0.0;
    double EstimatedRollingWorkJoules = 0.0;
    double GripMultiplier = 1.0;
};

struct SimulationTireThermalOutput final
{
    bool Valid = false;
    bool HasGroundGrip = false;
    double GripMultiplier = 1.0;
    double RearGripRelativeCeiling = 1.0;
    SimulationTireAxleReadout Front{};
    SimulationTireAxleReadout Rear{};
};

class SimulationTireThermal final
{
public:
    void Reset() noexcept;
    void Suspend() noexcept;
    SimulationTireThermalOutput Advance(const SimulationTireThermalFrame& frame) noexcept;
    const SimulationTireThermalOutput& Readout() const noexcept { return Last; }
    bool NeedsService() const noexcept;
    double ConservativeRetainedGrip() const noexcept;

private:
    using ThermalNetworkState = LateBrake::PhysicsResearch::ThermalNetworkState;
    struct AxleState final
    {
        ThermalNetworkState Network{};
        unsigned PreviousProbeMask = 0;
    };

    AxleState Front{};
    AxleState Rear{};
    std::uint64_t Epoch = 0;
    bool HasEpoch = false;
    SimulationTireThermalOutput Last{};
};
} // namespace latebrake
