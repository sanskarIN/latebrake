#include "Vehicles/SimulationTireThermal.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace latebrake
{
namespace
{
using LateBrake::PhysicsResearch::AdvanceThermalNetwork;
using LateBrake::PhysicsResearch::ThermalNetworkInput;
using LateBrake::PhysicsResearch::ThermalNetworkParameters;
using LateBrake::PhysicsResearch::ThermalNetworkState;

constexpr double MaxTireThermalSeconds = 0.10;
constexpr double MinTireThermalSeconds = 1.0e-5;
constexpr double MaxTireThermalSpeed = 15000.0;
constexpr double MaxTireThermalYaw = 12.0;
constexpr double MinimumTireProjectionToleranceCmPerSecond = 5.0;
constexpr double TireAmbientKelvin = 293.15;
constexpr double KelvinToCelsius = 273.15;
constexpr double TireGravityMetersPerSecondSquared = 9.80665;
constexpr double TireThermalSubstepSeconds = 1.0 / 120.0;
constexpr unsigned MaxTireThermalSubsteps = 16;
constexpr double HeatingMinimumSpeedCmPerSecond = 75.0;
constexpr double TireReferenceLoadFrontFraction = 0.5;
constexpr double TireEstimatedScrubConversion = 0.52;
constexpr double TireEstimatedRollingCoefficient = 0.009;
constexpr double TireMaximumScrubWatts = 38000.0;
constexpr double TireMaximumRollingWatts = 2000.0;
constexpr double TireTreadFadeStartCelsius = 86.0;
constexpr double TireTreadFadeEndCelsius = 130.0;
constexpr double TireCarcassFadeStartCelsius = 89.0;
constexpr double TireCarcassFadeEndCelsius = 140.0;
constexpr double MinimumTireThermalGrip = 0.70;
constexpr double TireServiceTreadCelsius = 100.0;

struct AxleContact final
{
    int Probes = 0;
    unsigned ProbeMask = 0;
    double SurfaceGrip = 1.0;
};

struct ContactReadout final
{
    bool Valid = false;
    AxleContact Front{};
    AxleContact Rear{};
};

struct WorkEstimate final
{
    double Rolling = 0.0;
    double Scrub = 0.0;
};

struct AxleEvolution final
{
    bool Valid = false;
    ThermalNetworkState Next{};
    SimulationTireAxleReadout Readout{};
};

bool ValidTireFrame(const SimulationTireThermalFrame& frame) noexcept
{
    if (!frame.Surface.Valid ||
        !std::isfinite(frame.DeltaSeconds) || frame.DeltaSeconds < MinTireThermalSeconds ||
        frame.DeltaSeconds > MaxTireThermalSeconds ||
        !std::isfinite(frame.PlanarCmPerSecond) || frame.PlanarCmPerSecond < 0.0 ||
        frame.PlanarCmPerSecond > MaxTireThermalSpeed ||
        !std::isfinite(frame.ForwardCmPerSecond) || !std::isfinite(frame.LateralCmPerSecond) ||
        !std::isfinite(frame.YawRadPerSecond) ||
        std::abs(frame.YawRadPerSecond) > MaxTireThermalYaw ||
        !std::isfinite(frame.MassKg) || frame.MassKg < 100.0 || frame.MassKg > 15000.0 ||
        !std::isfinite(frame.AxleOffsetCm) || frame.AxleOffsetCm < 50.0 ||
        frame.AxleOffsetCm > 350.0)
        return false;

    // Planar data come from one actual chassis velocity. Their magnitude
    // cannot be manufactured independently by steering or input axes.
    return std::hypot(frame.ForwardCmPerSecond, frame.LateralCmPerSecond) <=
        frame.PlanarCmPerSecond + MinimumTireProjectionToleranceCmPerSecond;
}

ContactReadout TraceEvidence(const SimulationSurfaceOutput& surface) noexcept
{
    if (surface.QualifiedProbes < 0 || surface.QualifiedProbes > 4)
        return {};

    ContactReadout result;
    double frontSum = 0.0;
    double rearSum = 0.0;
    for (unsigned index = 0; index < surface.Corners.size(); ++index)
    {
        const auto& contact = surface.Corners[index];
        if (!contact.Qualified)
            continue;
        if (!std::isfinite(contact.GripMultiplier) ||
            contact.GripMultiplier < 0.60 || contact.GripMultiplier > 1.0 ||
            !std::isfinite(contact.UnobservedSeconds) ||
            contact.UnobservedSeconds != 0.0)
            return {};

        if (index < 2)
        {
            ++result.Front.Probes;
            result.Front.ProbeMask |= 1u << index;
            frontSum += contact.GripMultiplier;
        }
        else
        {
            ++result.Rear.Probes;
            result.Rear.ProbeMask |= 1u << (index - 2u);
            rearSum += contact.GripMultiplier;
        }
    }

    const int observed = result.Front.Probes + result.Rear.Probes;
    // The surface provider may report the one raw supported probe for
    // diagnostics while withholding every live corner when there is no
    // drive support. Neither stale nor that single hit certifies heating.
    if (surface.HasDriveContact)
    {
        if (observed < 2 || observed != surface.QualifiedProbes)
            return {};
    }
    else if (observed != 0 || surface.QualifiedProbes >= 2)
    {
        return {};
    }

    if (result.Front.Probes > 0)
        result.Front.SurfaceGrip = frontSum / result.Front.Probes;
    if (result.Rear.Probes > 0)
        result.Rear.SurfaceGrip = rearSum / result.Rear.Probes;
    result.Valid = true;
    return result;
}

double ThermalRamp(double value, double redStart, double redEnd) noexcept
{
    const double x = std::clamp((value - redStart) / (redEnd - redStart), 0.0, 1.0);
    return x * x * (3.0 - 2.0 * x);
}

double ThermalGrip(const ThermalNetworkState& network) noexcept
{
    const double tread = network.kelvin[0] - KelvinToCelsius;
    const double body = network.kelvin[1] - KelvinToCelsius;
    const double treadFade = ThermalRamp(tread,
        TireTreadFadeStartCelsius, TireTreadFadeEndCelsius);
    const double carcassFade = ThermalRamp(body,
        TireCarcassFadeStartCelsius, TireCarcassFadeEndCelsius);
    return std::clamp(1.0 - 0.23 * treadFade - 0.08 * carcassFade,
        MinimumTireThermalGrip, 1.0);
}

WorkEstimate EstimateWork(const SimulationTireThermalFrame& frame,
    const AxleContact& contact, unsigned previousMask, double offset, double loadShare) noexcept
{
    const unsigned continuingMask = previousMask & contact.ProbeMask;
    const int continuing = static_cast<int>((continuingMask & 1u) != 0u) +
        static_cast<int>((continuingMask & 2u) != 0u);
    if (continuing == 0 ||
        frame.PlanarCmPerSecond < HeatingMinimumSpeedCmPerSecond)
        return {};

    // v(point) = v(chassis) + yaw x local offset, expressed on the
    // vehicle's right axis. This is chassis side scrub, NOT a measured
    // lateral tire slip angle or a longitudinal wheel slip ratio.
    const double lateral = std::abs(
        frame.LateralCmPerSecond + frame.YawRadPerSecond * offset);
    const double groundMetersPerSecond = frame.PlanarCmPerSecond * 0.01;
    const double scrubMetersPerSecond = lateral * 0.01;
    const double roadMetersPerSecond = std::abs(frame.ForwardCmPerSecond) * 0.01;
    const double normalProxy = frame.MassKg * TireGravityMetersPerSecondSquared *
        loadShare * (continuing * 0.5);
    const double scrubSeverity = std::clamp(
        1.7 * scrubMetersPerSecond / std::max(2.0, groundMetersPerSecond), 0.0, 1.0);
    const double scrubWatts = std::min(TireMaximumScrubWatts,
        normalProxy * contact.SurfaceGrip * scrubSeverity * scrubMetersPerSecond *
            TireEstimatedScrubConversion);
    const double rollWatts = std::min(TireMaximumRollingWatts,
        normalProxy * TireEstimatedRollingCoefficient * roadMetersPerSecond);
    // The work proxy is forced to zero when the observation cannot show
    // sustained rolling/scrub, regardless of throttle or brake request.
    return {rollWatts * frame.DeltaSeconds, scrubWatts * frame.DeltaSeconds};
}

ThermalNetworkParameters ParametersForAxle(const AxleContact& contact,
                                            double speed) noexcept
{
    ThermalNetworkParameters p;
    const double airflow = std::clamp(speed / 4500.0, 0.0, 1.0);
    p.treadAir += 45.0 * airflow;
    p.carcassAir += 22.0 * airflow;
    p.treadRoad *= contact.Probes * 0.5;
    return p;
}

AxleEvolution EstimateAxle(const SimulationTireThermalFrame& frame,
    const AxleContact& contact, const ThermalNetworkState& previous,
    unsigned previousMask, double offset, double loadShare) noexcept
{
    const auto parameters = ParametersForAxle(contact, frame.PlanarCmPerSecond);
    const auto work = EstimateWork(frame, contact, previousMask, offset, loadShare);
    const unsigned substeps = static_cast<unsigned>(
        std::ceil(frame.DeltaSeconds / TireThermalSubstepSeconds));
    if (substeps == 0 || substeps > MaxTireThermalSubsteps)
        return {};

    // Reuse the existing three-node thermal integrator. Substep the
    // admitted interval using constant proxy energy rate, no brake-to-tire
    // transfer from the separate live rotor model, and no fabricated wet
    // temperature. Node pressures are deliberately not exposed or used.
    const ThermalNetworkInput input{
        frame.DeltaSeconds / substeps, TireAmbientKelvin, TireAmbientKelvin,
        1.0, (work.Rolling + work.Scrub) / substeps, 0.0, 0.8, contact.Probes > 0};
    auto state = previous;
    for (unsigned i = 0; i < substeps; ++i)
    {
        const auto step = AdvanceThermalNetwork(parameters, state, input);
        if (!step.valid)
            return {};
        state = step.next;
    }
    return {true, state,
        {contact.Probes, state.kelvin[0] - KelvinToCelsius,
         state.kelvin[1] - KelvinToCelsius, work.Scrub, work.Rolling, ThermalGrip(state)}};
}
} // namespace

void SimulationTireThermal::Reset() noexcept
{
    Front = {};
    Rear = {};
    Epoch = 0;
    HasEpoch = false;
    Last = {};
}

void SimulationTireThermal::Suspend() noexcept
{
    // A pause, malformed sample or disconnected player is not time
    // in a heat/cooling model. Preserve accrued heat within this race.
    Front.PreviousProbeMask = 0;
    Rear.PreviousProbeMask = 0;
    HasEpoch = false;
    Last = {};
}

bool SimulationTireThermal::NeedsService() const noexcept
{
    return Front.Network.kelvin[0] - KelvinToCelsius >= TireServiceTreadCelsius ||
        Rear.Network.kelvin[0] - KelvinToCelsius >= TireServiceTreadCelsius;
}

double SimulationTireThermal::ConservativeRetainedGrip() const noexcept
{
    return std::min(ThermalGrip(Front.Network), ThermalGrip(Rear.Network));
}

SimulationTireThermalOutput SimulationTireThermal::Advance(
    const SimulationTireThermalFrame& frame) noexcept
{
    if (!ValidTireFrame(frame))
    {
        Suspend();
        return Last;
    }
    const auto contact = TraceEvidence(frame.Surface);
    if (!contact.Valid)
    {
        Suspend();
        return Last;
    }
    const bool sameEpoch = HasEpoch && Epoch == frame.ContactEpoch;
    const auto front = EstimateAxle(frame, contact.Front, Front.Network,
        sameEpoch ? Front.PreviousProbeMask : 0u, frame.AxleOffsetCm,
        TireReferenceLoadFrontFraction);
    const auto rear = EstimateAxle(frame, contact.Rear, Rear.Network,
        sameEpoch ? Rear.PreviousProbeMask : 0u, -frame.AxleOffsetCm,
        1.0 - TireReferenceLoadFrontFraction);
    if (!front.Valid || !rear.Valid)
    {
        // Atomic pair: one failed thermal estimate cannot advance the
        // other side or apply a stale fade to the real force paths.
        Suspend();
        return Last;
    }

    Front = {front.Next, contact.Front.ProbeMask};
    Rear = {rear.Next, contact.Rear.ProbeMask};
    Epoch = frame.ContactEpoch;
    HasEpoch = true;

    SimulationTireThermalOutput next;
    next.Valid = true;
    next.HasGroundGrip = frame.Surface.HasDriveContact;
    next.Front = front.Readout;
    next.Rear = rear.Readout;
    if (next.HasGroundGrip)
    {
        const int count = contact.Front.Probes + contact.Rear.Probes;
        next.GripMultiplier =
            (contact.Front.Probes * next.Front.GripMultiplier +
             contact.Rear.Probes * next.Rear.GripMultiplier) / count;
        // Thermal penalty is only absolute in the aggregate force cap.
        // A disproportionately warm rear may add a separate relative
        // ceiling, but a cooler rear can never invent extra force.
        if (contact.Rear.Probes > 0)
            next.RearGripRelativeCeiling =
                std::min(1.0, next.Rear.GripMultiplier / next.GripMultiplier);
    }
    Last = next;
    return Last;
}
} // namespace latebrake
