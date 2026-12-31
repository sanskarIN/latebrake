#pragma once

#include "Vehicles/ChassisGroundContactTraction.h"
#include "Vehicles/OpposingThrottleBraking.h"

#include <cstdint>

namespace latebrake
{
struct SimulationEngineBrakeSample final
{
    ChassisGroundContactSample Contact{};
    std::uint64_t ContactEpoch = 0;
    double ForwardCmPerSecond = 0.0;
    double MassKg = 0.0;
    OpposingThrottleBrakeOutput Requested{};
    bool DirectionSampleDiscontinuous = false;
};

enum class SimulationEngineBrakePhase
{
    Unavailable,
    ContactBaseline,
    Applying,
    Stable,
    StopTaper
};

struct SimulationEngineBrakeFrame final
{
    bool EvidenceValid = false;
    SimulationEngineBrakePhase Phase = SimulationEngineBrakePhase::Unavailable;
    OpposingThrottleBrakeOutput Delivered{};
    double EndRetardingDeceleration = 0.0;
};

// Shapes only the amount of an already classified local-Simulation
// opposite-pedal brake. No accelerator release tail, service pressure,
// wheel RPM, differential behavior or reversal authorization is inferred.
class SimulationEngineBrakeBlend final
{
public:
    SimulationEngineBrakeFrame Advance(const SimulationEngineBrakeSample& sample) noexcept;
    void Suspend() noexcept;

private:
    bool HasEndpoint = false;
    std::uint64_t Epoch = 0;
    unsigned RearMask = 0;
    int TravelSign = 0;
    double EndDeceleration = 0.0;
};
} // namespace latebrake
