#pragma once

#include "Vehicles/AutomaticTransmission.h"
#include "Vehicles/ChassisGroundContactTraction.h"

namespace latebrake
{
// Shared contact-only admission used by drive delivery and opposite-pedal
// braking. Two front-only contacts never confer rear drivetrain authority.
struct DrivenChassisContact final
{
    bool Valid = false;
    int DrivenProbes = 0;
    double Limit = 0.0;
};
DrivenChassisContact EvaluateDrivenChassisContact(
    const ChassisGroundContactSample& input) noexcept;

// Simulation Inspired player's supplemental drive delivery. Existing
// AutomaticTransmission owns gear selection. No wheel speed, crank sensor,
// measured clutch pressure or loss model is assumed on the Chaos box pawn.
struct SimulationDriveSample final
{
    ChassisGroundContactSample Contact{};
    AutomaticTransmissionState SelectedGear{};
    double ForwardCmPerSecond = 0.0;
    double EffectiveThrottle = 0.0;
    bool Braking = false;
};

enum class SimulationDrivePhase
{
    Unavailable,
    Uncoupled,
    Braking,
    DirectionInterlock,
    ShiftOpen,
    ShiftRecoupling,
    LaunchCoupling,
    RollingCoupled
};

struct SimulationDriveOutput final
{
    bool Valid = false;
    SimulationDrivePhase Phase = SimulationDrivePhase::Unavailable;
    int Gear = 1;
    int DrivenProbes = 0;
    double EndCoupling = 0.0;
    double MeanCoupling = 0.0;
    double ModeledEngineRpm = 900.0; // separate from any measured or displayed RPM
    double CurveFraction = 0.0;
    // Multiplies the existing common propulsion request for the local
    // Simulation Inspired pawn. Never a standalone force authorization.
    double DeliveryFactor = 0.0;
    // The existing combined-grip limiter consumes this as a ceiling;
    // callers must not multiply the same contact scale into torque again.
    double RearTractionLimit = 0.0;
    // Portion of this frame used to budget modeled drivetrain torque.
    // This reports a time-weighted request, not Chaos substep actuation.
    double CoupledIntervalSeconds = 0.0;
};

class SimulationDriveDelivery final
{
public:
    void Reset() noexcept;
    void Suspend() noexcept;
    SimulationDriveOutput Advance(const SimulationDriveSample& sample) noexcept;
    const SimulationDriveOutput& Readout() const noexcept { return Last; }

private:
    int PreviousGear = 0; // 0 means no accepted gear observation
    unsigned PreviousRearMask = 0;
    bool PreviousPoweredShiftWitness = false;
    double Coupling = 0.0;
    double ModeledRpm = 900.0;
    bool IsRecoupling = false;
    SimulationDriveOutput Last{};
};
} // namespace latebrake
