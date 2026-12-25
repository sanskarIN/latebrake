#include "Vehicles/SimulationAxleBrakes.h"

#include "Vehicles/PortableBrakeThermalInertia.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace latebrake
{
namespace
{
constexpr double NormalFrontRest = 0.5;
constexpr double MinimumNormalFraction = 0.20;
constexpr double AmbientCelsius = 25.0;
constexpr double MaximumCumulativeWorkJoules = 1.0e10;
constexpr double WorkShareEpsilon = 1.0e-9;
constexpr double CentimeterPerMeter = 100.0;

struct AxleTuning final
{
    double DemandFraction;
    double ApplySeconds;
    double ReleaseSeconds;
    double HeatCapacityKiloJoulesPerC;
    double ConvertedHeatFraction;
    double PassiveCooling;
    double AirflowCooling;
};

// Illustrative hydraulic timing and thermal setup for the current game
// chassis. No manufacturer, brake material or wheel sensor is implied.
constexpr AxleTuning FrontTune{0.62, 0.085, 0.055, 3.4, 0.72, 0.022, 0.11};
constexpr AxleTuning RearTune{0.38, 0.115, 0.070, 2.9, 0.69, 0.018, 0.08};

struct AxleProbeAdmission final
{
    bool Valid = false;
    int Front = 0;
    int Rear = 0;
    double Scale = 0.0;
    bool HasDriveContact = false;
};

AxleProbeAdmission ObserveAxleSupport(const ChassisGroundContactSample& input) noexcept
{
    // Use the same code as the actual whole-chassis force boundary. A
    // separate validity threshold here would invent or double-count support.
    const auto whole = EvaluateChassisGroundContact(input);
    if (!whole.Valid)
        return {};

    ChassisGroundContactSample front = input;
    ChassisGroundContactSample rear = input;
    for (unsigned index = 0; index < input.Probes.size(); ++index)
    {
        if (index < 2)
            rear.Probes[index] = {};
        else
            front.Probes[index] = {};
    }
    const auto frontResult = EvaluateChassisGroundContact(front);
    const auto rearResult = EvaluateChassisGroundContact(rear);
    if (!frontResult.Valid || !rearResult.Valid ||
        frontResult.SupportingProbes + rearResult.SupportingProbes != whole.SupportingProbes)
        return {};

    return {true, frontResult.SupportingProbes, rearResult.SupportingProbes,
        whole.ContactTractionScale, whole.HasDriveContact};
}

bool ValidCertificate(const SimulationAxleBrakeFrame& frame) noexcept
{
    const auto& bound = frame.ServiceCeiling;
    const double speed = frame.ForwardCmPerSecond;
    if (!bound.Valid || !std::isfinite(speed) ||
        std::abs(speed) > MaximumBrakeSpeedCmPerSecond ||
        !std::isfinite(frame.MassKg) ||
        frame.MassKg < 100.0 || frame.MassKg > 15000.0 ||
        !std::isfinite(bound.ForwardForce) ||
        !std::isfinite(bound.DecelerationCmPerSecondSquared) ||
        bound.DecelerationCmPerSecondSquared < 0.0 ||
        bound.DecelerationCmPerSecondSquared > 2.0 * SimulationServiceBrakeDeceleration)
        return false;

    if (!std::isfinite(frame.FrontSurfaceGrip) || !std::isfinite(frame.RearSurfaceGrip) ||
        frame.FrontSurfaceGrip < 0.60 || frame.FrontSurfaceGrip > 1.0 ||
        frame.RearSurfaceGrip < 0.60 || frame.RearSurfaceGrip > 1.0 ||
        !std::isfinite(frame.FrontTireThermalGrip) || !std::isfinite(frame.RearTireThermalGrip) ||
        frame.FrontTireThermalGrip < 0.70 || frame.FrontTireThermalGrip > 1.0 ||
        frame.RearTireThermalGrip < 0.70 || frame.RearTireThermalGrip > 1.0)
        return false;

    if (frame.HasNormalEstimate &&
        (!std::isfinite(frame.FrontNormalFraction) ||
         frame.FrontNormalFraction < MinimumNormalFraction ||
         frame.FrontNormalFraction > 1.0 - MinimumNormalFraction))
        return false;

    if (bound.ForwardForce != 0.0 &&
        (!frame.ServiceRequested || speed == 0.0 ||
         std::signbit(speed) == std::signbit(bound.ForwardForce)))
        return false;

    // Guard the consistency of the engine-neutral frame contract instead
    // of accepting contradictory signed force and longitudinal acceleration.
    const double expectedMagnitude = frame.MassKg * bound.DecelerationCmPerSecondSquared;
    if (std::abs(std::abs(bound.ForwardForce) - expectedMagnitude) >
        1.0e-7 + expectedMagnitude * 1.0e-12)
        return false;

    const double duration = frame.ContactSample.DeltaSeconds;
    return std::isfinite(duration) && duration > 0.0 && duration <= MaxBrakeFrameSeconds &&
        bound.DecelerationCmPerSecondSquared * duration <=
            0.85 * std::abs(speed) + 1.0e-8;
}

struct PressureStep final
{
    double Mean = 0.0;
    double End = 0.0;
};

PressureStep PressureForFrame(double previous, bool requested,
                              double duration, const AxleTuning& tuning) noexcept
{
    const double target = requested ? 1.0 : 0.0;
    const double choice = requested ? tuning.ApplySeconds : tuning.ReleaseSeconds;
    const double step = duration / choice;
    const double change = target - previous;
    const double approach = -std::expm1(-step);
    // Exact mean in the constant-input interval. Taylor form gives a
    // finite nonzero first response at very small admitted timesteps.
    const double meanApproach = step < 1.0e-4
        ? step * (0.5 - step * (1.0 / 6.0 - step / 24.0))
        : 1.0 - approach / step;
    return {
        std::clamp(previous + change * meanApproach, 0.0, 1.0),
        std::clamp(previous + change * approach, 0.0, 1.0)};
}

PortableBrakeThermalResult CoolAndHeat(const AxleTuning& tuning, double rotor,
    double workJoules, double elapsed, double speedCmPerSecond) noexcept
{
    return EstimatePortableBrakeThermalStep({
        elapsed, rotor, AmbientCelsius,
        workJoules * tuning.ConvertedHeatFraction * 0.001,
        tuning.HeatCapacityKiloJoulesPerC, tuning.PassiveCooling,
        tuning.AirflowCooling, std::min(120.0, speedCmPerSecond / CentimeterPerMeter)});
}

double ColdOrFadedEfficiency(double rotor, double duration) noexcept
{
    // Read the established pad-efficiency curve at the committed rotor
    // temperature by requesting zero input and zero cooling.
    return EstimatePortableBrakeThermalStep({
        duration, rotor, AmbientCelsius, 0.0, 1.0, 0.0, 0.0, 0.0})
        .EstimatedPadEfficiency;
}

SimulationBrakeAxleDecision AllocateAxle(int probes, double share,
    double previousPressure, double temperature, bool requested, double elapsed,
    double bodyCeiling, bool canBrake, const AxleTuning& tuning) noexcept
{
    SimulationBrakeAxleDecision result;
    result.SupportingProbes = probes;
    result.WeightShare = share;
    result.PadEfficiency = ColdOrFadedEfficiency(temperature, elapsed);
    if (!canBrake || probes <= 0)
        return result;

    const auto pressure = PressureForFrame(previousPressure, requested, elapsed, tuning);
    result.EndPressure = pressure.End;
    result.MeanPressure = pressure.Mean;
    result.CapacityForce = bodyCeiling * share;
    if (requested)
    {
        const double pressureDemand = bodyCeiling * tuning.DemandFraction *
            pressure.Mean * result.PadEfficiency;
        result.AppliedForce = std::min(pressureDemand, result.CapacityForce);
    }
    return result;
}

double ModeledBrakeWork(double force, double speed, double mass, double duration) noexcept
{
    // Under the one additional submitted brake force only, displacement
    // over the admitted interval is v0*t - 0.5*a*t*t. Never pretend the
    // entire measured Chaos velocity change belonged to this actuator.
    const double kinetic = 0.5 * mass *
        (speed / CentimeterPerMeter) * (speed / CentimeterPerMeter);
    const double average = std::max(0.0, speed - 0.5 * force * duration / mass);
    return std::clamp(force * average * duration /
        (CentimeterPerMeter * CentimeterPerMeter), 0.0, kinetic);
}

bool SubmittedForceMatches(double expected, double reported) noexcept
{
    if (!std::isfinite(reported))
        return false;
    if (expected == 0.0)
        return reported == 0.0;
    if (reported == 0.0 || std::signbit(expected) != std::signbit(reported))
        return false;
    // The Chaos boundary retains the existing float force/multiplier
    // operations; this relative allowance only covers that conversion.
    return std::abs(reported - expected) <= 1.0e-6 + 2.0e-6 * std::abs(expected);
}

double BoundedAccumulation(double total, double added) noexcept
{
    return std::min(MaximumCumulativeWorkJoules, total + added);
}
} // namespace

void SimulationAxleBrakes::ClearPending() noexcept
{
    Pending = {};
    PendingDeltaSeconds = 0.0;
    PendingForwardSpeed = 0.0;
    PendingMassKg = 0.0;
}

void SimulationAxleBrakes::Reset() noexcept
{
    ClearPending();
    Front = {};
    Rear = {};
    Telemetry = {};
    // Preserve receipt monotonicity across resets so an old proposal can
    // never authorize a new frame with a coincidentally reused number.
}

void SimulationAxleBrakes::Suspend() noexcept
{
    ClearPending();
    Front.Pressure = 0.0;
    Rear.Pressure = 0.0;
    Telemetry.Valid = false;
}

SimulationAxleBrakeProposal SimulationAxleBrakes::Propose(
    const SimulationAxleBrakeFrame& frame) noexcept
{
    if (Pending.Valid || NextReceipt == std::numeric_limits<std::uint64_t>::max() ||
        !ValidCertificate(frame))
        return {};

    const auto support = ObserveAxleSupport(frame.ContactSample);
    if (!support.Valid)
        return {};

    const double duration = frame.ContactSample.DeltaSeconds;
    const double frontNormal = frame.HasNormalEstimate
        ? frame.FrontNormalFraction : NormalFrontRest;
    // Determine relative allocation, not a second surface multiplier
    // on the already grip-limited total service force.
    const double frontRelative =
        frontNormal * (support.Front * 0.5) * frame.FrontSurfaceGrip *
        frame.FrontTireThermalGrip;
    const double rearRelative =
        (1.0 - frontNormal) * (support.Rear * 0.5) * frame.RearSurfaceGrip *
        frame.RearTireThermalGrip;
    const double supportSum = frontRelative + rearRelative;
    const bool qualified = support.HasDriveContact && supportSum > WorkShareEpsilon;
    const double frontShare = qualified ? frontRelative / supportSum : 0.0;
    const double rearShare = qualified ? rearRelative / supportSum : 0.0;
    const double ceiling = std::abs(frame.ServiceCeiling.ForwardForce);
    const bool requested = frame.ServiceRequested && qualified;
    SimulationAxleBrakeProposal plan;
    plan.ContactScale = support.Scale;
    plan.Front = AllocateAxle(support.Front, frontShare, Front.Pressure, Front.RotorCelsius,
        requested, duration, ceiling, qualified, FrontTune);
    plan.Rear = AllocateAxle(support.Rear, rearShare, Rear.Pressure, Rear.RotorCelsius,
        requested, duration, ceiling, qualified, RearTune);
    if (plan.Front.PadEfficiency <= 0.0 || plan.Rear.PadEfficiency <= 0.0)
        return {};

    // Both channels oppose measured signed travel. Keep the existing
    // whole-car anti-reversal/service boundary as an independent ceiling,
    // including degenerate completely unsupported contact.
    const double demand = plan.Front.AppliedForce + plan.Rear.AppliedForce;
    const double force = std::min(demand, ceiling);
    const double partitionScale = demand > force && demand > 0.0 ? force / demand : 1.0;
    plan.Front.AppliedForce = std::copysign(
        partitionScale * plan.Front.AppliedForce, frame.ServiceCeiling.ForwardForce);
    plan.Rear.AppliedForce = std::copysign(
        partitionScale * plan.Rear.AppliedForce, frame.ServiceCeiling.ForwardForce);
    plan.ChassisRequest = {true, std::copysign(force, frame.ServiceCeiling.ForwardForce),
        force / frame.MassKg};
    plan.Valid = true;
    plan.Receipt = ++NextReceipt;

    Pending = plan;
    PendingDeltaSeconds = duration;
    PendingForwardSpeed = std::abs(frame.ForwardCmPerSecond);
    PendingMassKg = frame.MassKg;
    return plan;
}

bool SimulationAxleBrakes::RejectUnsubmitted(std::uint64_t receipt) noexcept
{
    if (!Pending.Valid || receipt == 0 || receipt != Pending.Receipt)
        return false;
    Suspend();
    return true;
}

bool SimulationAxleBrakes::CommitSubmitted(std::uint64_t receipt, double forwardForce) noexcept
{
    if (!Pending.Valid || receipt == 0 || receipt != Pending.Receipt)
        return false;
    const double expected = Pending.ChassisRequest.ForwardForce * Pending.ContactScale;
    if (!SubmittedForceMatches(expected, forwardForce))
        return false;

    const double magnitude = std::min(std::abs(forwardForce), std::abs(expected));
    const double work = ModeledBrakeWork(magnitude, PendingForwardSpeed,
        PendingMassKg, PendingDeltaSeconds);
    const double frontFraction = magnitude > 0.0
        ? std::clamp(std::abs(Pending.Front.AppliedForce / Pending.ChassisRequest.ForwardForce),
              0.0, 1.0)
        : 0.0;
    const double frontWork = work * frontFraction;
    const double rearWork = work - frontWork;
    const auto nextFront = CoolAndHeat(FrontTune, Front.RotorCelsius,
        frontWork, PendingDeltaSeconds, PendingForwardSpeed);
    const auto nextRear = CoolAndHeat(RearTune, Rear.RotorCelsius,
        rearWork, PendingDeltaSeconds, PendingForwardSpeed);
    if (!nextFront.Valid || !nextRear.Valid)
        return false;

    // All checks have passed; no successful state change before this point.
    Front = {Pending.Front.EndPressure, nextFront.NextCelsius,
        BoundedAccumulation(Front.AccumulatedWorkJoules, frontWork)};
    Rear = {Pending.Rear.EndPressure, nextRear.NextCelsius,
        BoundedAccumulation(Rear.AccumulatedWorkJoules, rearWork)};
    Telemetry = {true, receipt, forwardForce,
        {Front.RotorCelsius, frontWork, Front.AccumulatedWorkJoules},
        {Rear.RotorCelsius, rearWork, Rear.AccumulatedWorkJoules}};
    ClearPending();
    return true;
}
} // namespace latebrake
