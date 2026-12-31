#include "Vehicles/SimulationDriveDelivery.h"

#include "Racecraft/EngineTorqueModel.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
constexpr double MaxDriveFrameSeconds = 0.10;
constexpr double MaxForwardSpeedCmPerSecond = 20000.0;
constexpr double DriverTorqueDeadband = 0.02;
constexpr double OpposedTravelThresholdCmPerSecond = 100.0;
constexpr double LaunchEndSpeedCmPerSecond = 650.0;
constexpr double OneDrivenProbeAuthority = 0.55;
constexpr double IdleRpm = 900.0;
constexpr double FreeLaunchTargetRpm = 3200.0;
constexpr double FreeShiftTargetRpm = 3800.0;
constexpr double MaximumModeledRpm = 8000.0;
constexpr double EngineAccelerationSeconds = 0.19;
constexpr double EngineDecaySeconds = 0.15;
constexpr double LaunchCouplingSeconds = 0.16;
constexpr double RollingCouplingSeconds = 0.10;
constexpr double ShiftRecouplingSeconds = 0.13;
constexpr double ReleaseCouplingSeconds = 0.065;
constexpr double RecoupledThreshold = 0.92;
constexpr double ShiftIntervalEpsilon = 1.0e-9;
constexpr double MaxBoundaryVerticalCmPerSecond = 105.0;

} // namespace

DrivenChassisContact EvaluateDrivenChassisContact(
    const ChassisGroundContactSample& input) noexcept
{
    // Keep the live, qualified contact function authoritative for both
    // whole body and driven-probe admission. The rear two are the same
    // indices used by the player's actual FL, FR, RL, RR traces.
    const auto total = EvaluateChassisGroundContact(input);
    if (!total.Valid)
        return {};
    ChassisGroundContactSample rear = input;
    rear.Probes[0] = {};
    rear.Probes[1] = {};
    const auto driven = EvaluateChassisGroundContact(rear);
    if (!driven.Valid || driven.SupportingProbes > total.SupportingProbes ||
        driven.SupportingProbes < 0 || driven.SupportingProbes > 2)
        return {};

    const double rearFactor = driven.SupportingProbes == 2 ? 1.0 :
        driven.SupportingProbes == 1 ? OneDrivenProbeAuthority : 0.0;
    return {true, driven.SupportingProbes,
        total.HasDriveContact ? total.ContactTractionScale * rearFactor : 0.0};
}

namespace
{
bool ValidShiftReceipt(const AutomaticTransmissionState& selected, double dt) noexcept
{
    if (!selected.HasShiftInterval)
        return selected.ShiftOpenSeconds == 0.0; // only older caller/fixture
    return std::isfinite(selected.ShiftOpenSeconds) &&
        selected.ShiftOpenSeconds >= 0.0 && selected.ShiftOpenSeconds <= dt &&
        (!selected.Shifting || dt - selected.ShiftOpenSeconds <= ShiftIntervalEpsilon);
}

unsigned ObservedRearMask(const ChassisGroundContactSample& admitted) noexcept
{
    unsigned mask = 0;
    for (unsigned i = 2; i < admitted.Probes.size(); ++i)
    {
        const auto& hit = admitted.Probes[i];
        if (hit.Hit && hit.DistanceCm <= ChassisContactMaximumSupportedHeightCm &&
            hit.GroundNormalZ >= ChassisContactMinimumGroundNormalZ)
            mask |= 1u << i;
    }
    return mask;
}

bool ValidInput(const SimulationDriveSample& sample) noexcept
{
    const auto& selected = sample.SelectedGear;
    const bool recognized = selected.Gear == -1 ||
        (selected.Gear >= 1 && selected.Gear <= AutomaticTransmission::ForwardGearCount);
    return std::isfinite(sample.Contact.DeltaSeconds) &&
        sample.Contact.DeltaSeconds > 0.0 &&
        sample.Contact.DeltaSeconds <= MaxDriveFrameSeconds &&
        std::isfinite(sample.ForwardCmPerSecond) &&
        std::abs(sample.ForwardCmPerSecond) <= MaxForwardSpeedCmPerSecond &&
        std::isfinite(sample.EffectiveThrottle) &&
        std::abs(sample.EffectiveThrottle) <= 1.0 &&
        selected.Valid && recognized &&
        ValidShiftReceipt(selected, sample.Contact.DeltaSeconds) &&
        selected.EstimatedRpm >= 750 &&
        selected.EstimatedRpm <= MaximumModeledRpm &&
        std::isfinite(selected.PropulsionFactor) &&
        selected.PropulsionFactor >= 0.0 && selected.PropulsionFactor <= 1.0;
}

struct TimeResponse final
{
    double Mean = 0.0;
    double End = 0.0;
};

TimeResponse Approach(double prior, double target, double elapsed, double seconds) noexcept
{
    const double x = elapsed / seconds;
    const double step = -std::expm1(-x);
    // Constant target during the observed interval. Small x uses a series
    // for the average to retain slow relaxation without cancellation.
    const double meanStep = x < 1.0e-4
        ? x * (0.5 - x * (1.0 / 6.0 - x / 24.0))
        : 1.0 - step / x;
    const double delta = target - prior;
    const double low = std::min(prior, target);
    const double high = std::max(prior, target);
    return {std::clamp(prior + delta * meanStep, low, high),
            std::clamp(prior + delta * step, low, high)};
}

double UnitSmooth(double input) noexcept
{
    const double x = std::clamp(input, 0.0, 1.0);
    return x * x * (3.0 - 2.0 * x);
}

bool OpposingMotion(double throttle, double speed) noexcept
{
    return (throttle < -DriverTorqueDeadband && speed > OpposedTravelThresholdCmPerSecond) ||
        (throttle > DriverTorqueDeadband && speed < -OpposedTravelThresholdCmPerSecond);
}

bool WantsSelectedGear(double throttle, int gear) noexcept
{
    return (throttle < -DriverTorqueDeadband && gear == -1) ||
        (throttle > DriverTorqueDeadband && gear > 0);
}

double FreeRpm(double demand, double upper) noexcept
{
    return IdleRpm + (upper - IdleRpm) * std::sqrt(std::clamp(demand, 0.0, 1.0));
}

struct TorqueReference final
{
    racecraft::EnginePowerParameters Engine = racecraft::DefaultTouringEngine();
    double PeakNm = 0.0;

    TorqueReference() noexcept
    {
        for (int i = 0; i < Engine.CurvePoints; ++i)
        {
            PeakNm = std::max(PeakNm,
                Engine.Curve[static_cast<unsigned>(i)].TorqueNm);
        }
    }
};

double CurveOutput(double rpm) noexcept
{
    // Use only the existing original touring torque curve. The target
    // car has no wheel/shaft, measured engine temperature, fuel or turbo
    // sensor, so none of that standalone engine state is inferred here.
    static const TorqueReference reference{};
    if (reference.PeakNm <= 0.0)
        return 0.0;
    const auto point = racecraft::SampleTorqueCurve(reference.Engine, rpm);
    return std::clamp(point.TorqueNm / reference.PeakNm, 0.0, 1.0);
}
} // namespace

void SimulationDriveDelivery::Reset() noexcept
{
    PreviousGear = 0;
    PreviousRearMask = 0;
    PreviousPoweredShiftWitness = false;
    Coupling = 0.0;
    ModeledRpm = IdleRpm;
    IsRecoupling = false;
    Last = {};
}

void SimulationDriveDelivery::Suspend() noexcept
{
    Reset();
}

SimulationDriveOutput SimulationDriveDelivery::Advance(
    const SimulationDriveSample& sample) noexcept
{
    if (!ValidInput(sample))
    {
        Suspend();
        return Last;
    }
    const auto contact = EvaluateDrivenChassisContact(sample.Contact);
    if (!contact.Valid)
    {
        Suspend();
        return Last;
    }

    const auto& current = sample.SelectedGear;
    const double elapsed = sample.Contact.DeltaSeconds;
    const double throttle = sample.EffectiveThrottle;
    const double demand = std::abs(throttle);
    const double roadSpeed = std::abs(sample.ForwardCmPerSecond);
    const double gearedRpm = std::clamp(static_cast<double>(current.EstimatedRpm),
        IdleRpm, MaximumModeledRpm);
    const unsigned rearMask = ObservedRearMask(sample.Contact);
    const bool quietContact = std::abs(sample.Contact.ChassisVerticalSpeedCmPerSecond) <=
        MaxBoundaryVerticalCmPerSecond;
    const bool witnessedOpen = Last.Valid && Last.Phase == SimulationDrivePhase::ShiftOpen &&
        PreviousPoweredShiftWitness && PreviousGear == current.Gear &&
        rearMask != 0 && PreviousRearMask == rearMask && quietContact;
    const double leadingOpen = current.HasShiftInterval ? current.ShiftOpenSeconds : 0.0;
    double engineInterval = elapsed;

    // This is an observed transition, never an independent gear selector.
    // Even if the shift flag was not visible on the sampling cadence, a
    // change in the upstream gear prevents reuse of a closed clutch.
    if (PreviousGear != 0 && PreviousGear != current.Gear)
    {
        Coupling = 0.0;
        IsRecoupling = true;
    }
    PreviousGear = current.Gear;
    PreviousRearMask = rearMask;

    SimulationDriveOutput next;
    next.Valid = true;
    next.Gear = current.Gear;
    next.DrivenProbes = contact.DrivenProbes;
    next.RearTractionLimit = contact.Limit;
    double rpmTarget = IdleRpm;
    if (sample.Braking)
    {
        next.Phase = SimulationDrivePhase::Braking;
        Coupling = 0.0;
        rpmTarget = gearedRpm;
    }
    else if (contact.Limit == 0.0)
    {
        next.Phase = SimulationDrivePhase::Uncoupled;
        Coupling = 0.0;
        rpmTarget = FreeRpm(demand, FreeLaunchTargetRpm);
    }
    else if (OpposingMotion(throttle, sample.ForwardCmPerSecond) ||
            (demand > DriverTorqueDeadband && !WantsSelectedGear(throttle, current.Gear)))
    {
        next.Phase = SimulationDrivePhase::DirectionInterlock;
        Coupling = 0.0;
        rpmTarget = gearedRpm;
    }
    else if (current.Shifting ||
             (demand > DriverTorqueDeadband && leadingOpen > 0.0 &&
              (!witnessedOpen || elapsed - leadingOpen <= ShiftIntervalEpsilon)))
    {
        next.Phase = SimulationDrivePhase::ShiftOpen;
        Coupling = 0.0;
        IsRecoupling = true;
        // True shift, exact boundary, or a crossing without the old
        // open gear/rear-contact witness: no torque in this frame.
        // The modeled unloaded spin is bookkeeping only.
        rpmTarget = FreeRpm(demand, FreeShiftTargetRpm);
    }
    else if (demand <= DriverTorqueDeadband)
    {
        next.Phase = SimulationDrivePhase::Uncoupled;
        const auto release = Approach(Coupling, 0.0, elapsed, ReleaseCouplingSeconds);
        next.EndCoupling = release.End;
        next.MeanCoupling = release.Mean;
        Coupling = release.End;
        rpmTarget = IdleRpm + Coupling * (gearedRpm - IdleRpm);
    }
    else
    {
        if (leadingOpen > 0.0)
        {
            // The selector confirms a leading open span and previous
            // measured state confirms the same gear and rear contacts.
            // Integrate virtual unloaded RPM there, but no clutch work.
            const double free = FreeRpm(demand, FreeShiftTargetRpm);
            const double response = free >= ModeledRpm
                ? EngineAccelerationSeconds : EngineDecaySeconds;
            const auto open = Approach(ModeledRpm, free, leadingOpen, response);
            ModeledRpm = std::clamp(open.End, IdleRpm, MaximumModeledRpm);
            Coupling = 0.0;
            IsRecoupling = true;
            engineInterval = elapsed - leadingOpen;
        }

        const double rolling = UnitSmooth(roadSpeed / LaunchEndSpeedCmPerSecond);
        const double initialLaunch = 0.53 + 0.26 * demand;
        const double target = initialLaunch + (1.0 - initialLaunch) * rolling;
        const bool recoupled = Coupling >= RecoupledThreshold * target;
        IsRecoupling = IsRecoupling && !recoupled;
        const bool atLaunch = roadSpeed < LaunchEndSpeedCmPerSecond;
        const double response = IsRecoupling ? ShiftRecouplingSeconds :
            atLaunch ? LaunchCouplingSeconds : RollingCouplingSeconds;
        next.Phase = IsRecoupling ? SimulationDrivePhase::ShiftRecoupling :
            atLaunch ? SimulationDrivePhase::LaunchCoupling :
                SimulationDrivePhase::RollingCoupled;
        const auto clutch = Approach(Coupling, target, engineInterval, response);
        next.CoupledIntervalSeconds = engineInterval;
        next.EndCoupling = clutch.End;
        // The common physical request is a full-tick mean. The leading
        // open span contributes exactly zero, not a guessed stale torque.
        next.MeanCoupling = clutch.Mean * (engineInterval / elapsed);
        Coupling = clutch.End;

        // No loaded rotating shaft is integrated independently of Chaos.
        // Use the existing speed/gear-derived RPM as a reference and
        // blend toward a bounded virtual throttle target on launch.
        const double unloaded = std::max(gearedRpm, FreeRpm(demand, FreeLaunchTargetRpm));
        rpmTarget = gearedRpm + (unloaded - gearedRpm) * (1.0 - clutch.Mean);
    }

    const double rpmResponse = rpmTarget >= ModeledRpm
        ? EngineAccelerationSeconds : EngineDecaySeconds;
    const auto engine = Approach(ModeledRpm, rpmTarget, engineInterval, rpmResponse);
    ModeledRpm = std::clamp(engine.End, IdleRpm, MaximumModeledRpm);
    next.ModeledEngineRpm = ModeledRpm;
    if (next.Phase == SimulationDrivePhase::LaunchCoupling ||
        next.Phase == SimulationDrivePhase::RollingCoupled ||
        next.Phase == SimulationDrivePhase::ShiftRecoupling)
    {
        next.CurveFraction = CurveOutput(engine.Mean);
        next.DeliveryFactor = std::clamp(next.MeanCoupling * next.CurveFraction, 0.0, 1.0);
    }
    // A late/neutral/released input cannot manufacture pre-shift demand
    // from an open selector bit. Retain an admitted powered observation
    // only while the trusted shift or its exact boundary is still visible.
    PreviousPoweredShiftWitness = next.Phase == SimulationDrivePhase::ShiftOpen &&
        demand > DriverTorqueDeadband && WantsSelectedGear(throttle, current.Gear) &&
        contact.Limit > 0.0 && quietContact &&
        (current.Shifting || (witnessedOpen && leadingOpen > 0.0));
    Last = next;
    return Last;
}
} // namespace latebrake
