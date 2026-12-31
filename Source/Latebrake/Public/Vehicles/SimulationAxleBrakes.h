#pragma once

#include "Vehicles/ChassisGroundContactTraction.h"
#include "Vehicles/GripLimitedBraking.h"

#include <cstdint>

namespace latebrake
{
// The player is still a single Chaos rigid body. These are modeled front
// and rear service-brake channels, not independently simulated wheels.
struct SimulationAxleBrakeFrame final
{
    ChassisGroundContactSample ContactSample{};
    GripLimitedBrakingOutput ServiceCeiling{}; // non-faded, before contact scale
    double ForwardCmPerSecond = 0.0;
    double MassKg = 0.0;
    double FrontNormalFraction = 0.5; // inferred static + longitudinal transfer
    bool HasNormalEstimate = false;
    bool ServiceRequested = false;
    // Relative axle allocation only. Whole-body service ceiling already
    // incorporates the mixed footprint's absolute surface grip.
    double FrontSurfaceGrip = 1.0;
    double RearSurfaceGrip = 1.0;
    // Separate estimated thermal fraction, allocation only. The aggregate
    // of this effect is already in the admitted wheel-free chassis cap.
    double FrontTireThermalGrip = 1.0;
    double RearTireThermalGrip = 1.0;
};

struct SimulationBrakeAxleDecision final
{
    int SupportingProbes = 0;
    double WeightShare = 0.0;   // relative within qualified chassis support
    double MeanPressure = 0.0;  // modeled service channel in [0,1]
    double EndPressure = 0.0;
    double PadEfficiency = 1.0; // estimated, not measured
    double CapacityForce = 0.0;  // unsigned, before whole-chassis contact scale
    double AppliedForce = 0.0;   // signed, before whole-chassis contact scale
};

struct SimulationAxleBrakeProposal final
{
    bool Valid = false;
    std::uint64_t Receipt = 0;
    GripLimitedBrakingOutput ChassisRequest{}; // subtracts from the same lateral budget
    double ContactScale = 0.0;     // apply once at the existing chassis callsite
    SimulationBrakeAxleDecision Front{};
    SimulationBrakeAxleDecision Rear{};
};

struct SimulationAxleBrakeAxleTelemetry final
{
    double RotorCelsius = 25.0; // model estimate only
    double LastModeledWorkJoules = 0.0;
    double AccumulatedModeledWorkJoules = 0.0;
};

struct SimulationAxleBrakeTelemetry final
{
    bool Valid = false;
    std::uint64_t AcceptedReceipt = 0;
    double SubmittedForwardForce = 0.0;
    SimulationAxleBrakeAxleTelemetry Front{};
    SimulationAxleBrakeAxleTelemetry Rear{};
};

class SimulationAxleBrakes final
{
public:
    // Reset starts a new race. Suspend discards uncommitted work and clears
    // pressure, but deliberately preserves already committed rotor heat.
    void Reset() noexcept;
    void Suspend() noexcept;

    // Exactly one proposal may exist at a time. An abandoned one cannot
    // supply energy to a later frame or silently update the stored state.
    SimulationAxleBrakeProposal Propose(const SimulationAxleBrakeFrame& frame) noexcept;
    bool CommitSubmitted(std::uint64_t receipt, double forwardForce) noexcept;
    bool RejectUnsubmitted(std::uint64_t receipt) noexcept;

    const SimulationAxleBrakeTelemetry& GetTelemetry() const noexcept { return Telemetry; }
    bool HasPendingProposal() const noexcept { return Pending.Valid; }

private:
    struct AxleState final
    {
        double Pressure = 0.0;
        double RotorCelsius = 25.0;
        double AccumulatedWorkJoules = 0.0;
    };

    AxleState Front{};
    AxleState Rear{};
    SimulationAxleBrakeProposal Pending{};
    SimulationAxleBrakeTelemetry Telemetry{};
    double PendingDeltaSeconds = 0.0;
    double PendingForwardSpeed = 0.0;
    double PendingMassKg = 0.0;
    std::uint64_t NextReceipt = 0;

    void ClearPending() noexcept;
};
} // namespace latebrake
