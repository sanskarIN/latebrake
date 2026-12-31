#pragma once

#include "Vehicles/ChassisGroundContactTraction.h"
#include "Vehicles/OpposingThrottleBraking.h"
#include "Vehicles/SimulationEngineBrakeBlend.h"

#include <cstdint>

namespace latebrake
{
// Chassis-projected travel only. No sensed wheel rotation or gearbox input.
struct SimulationDirectionSample final
{
    ChassisGroundContactSample Contact{};
    std::uint64_t ContactEpoch = 0;
    double ForwardCmPerSecond = 0.0;
    double PlanarCmPerSecond = 0.0;
    double MassKg = 0.0;
    double EffectiveThrottle = 0.0;
    double GripScale = 1.0;
    double LoadTractionCeiling = 0.0;
    double RelativeRearGripCeiling = 1.0;
    bool BrakeHeld = false;
};

enum class SimulationDirectionPhase
{
    Unavailable,
    BrakePriority,
    Coasting,
    Discontinuity,
    OppositePedalBraking,
    ConfirmingNearStop,
    Propulsion
};

struct SimulationDirectionOutput final
{
    bool Valid = false;
    SimulationDirectionPhase Phase = SimulationDirectionPhase::Unavailable;
    // The shared bounded force receipt is already rear-contact scaled.
    OpposingThrottleBrakeOutput Brake{};
    double EndNearStopSeconds = 0.0;

    bool AllowsPropulsion() const noexcept
    {
        return Valid && Phase == SimulationDirectionPhase::Propulsion;
    }
};

class SimulationDirectionChange final
{
public:
    void Suspend() noexcept;
    SimulationDirectionOutput Advance(const SimulationDirectionSample& input) noexcept;

private:
    SimulationEngineBrakeBlend EngineBrake;
    std::uint64_t PreviousEpoch = 0;
    double PreviousSpeed = 0.0;
    double NearStopSeconds = 0.0;
    int PreviousDemand = 0;
    bool HasObservation = false;
    bool ReversalPending = false;
    bool ConfirmedNearStop = false;
};
} // namespace latebrake
