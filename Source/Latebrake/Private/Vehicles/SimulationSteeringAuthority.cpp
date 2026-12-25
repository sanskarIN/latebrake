#include "Vehicles/SimulationSteeringAuthority.h"

#include "Vehicles/SprungGripReattachment.h"
#include "Vehicles/GripLimitedBraking.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
constexpr double MinimumSteeringFrontLoadFraction = 0.20;
constexpr double MaximumSteeringFrontLoadFraction = 0.80;
constexpr double NominalSteeringFrontFraction = 0.50;
constexpr double MaximumFrontServiceForce = 15000.0 * 2.0 * SimulationServiceBrakeDeceleration;
constexpr double SteeringForceRoundoff = 1.0e-7;
constexpr double SteeringAuthorityEpsilon = 1.0e-10;

struct FrontSteeringContact final
{
    bool Valid = false;
    bool CanSteer = false;
    int FrontProbes = 0;
};

FrontSteeringContact AdmitFrontSteering(const ChassisGroundContactSample& ground) noexcept
{
    const auto chassis = EvaluateChassisGroundContact(ground);
    if (!chassis.Valid)
        return {};

    // Observe the actual front two traces with the same validation as
    // drive/brake, not decorative wheel pose, ground masks or a new ray.
    ChassisGroundContactSample front = ground;
    front.Probes[2] = {};
    front.Probes[3] = {};
    const auto observers = EvaluateChassisGroundContact(front);
    if (!observers.Valid || observers.SupportingProbes < 0 ||
        observers.SupportingProbes > 2 || observers.SupportingProbes > chassis.SupportingProbes)
        return {};
    return {true, chassis.HasDriveContact && observers.SupportingProbes > 0,
        observers.SupportingProbes};
}

bool ValidSteeringCoefficients(const SimulationSteeringFrame& frame) noexcept
{
    if (!std::isfinite(frame.FrontSurfaceGrip) || frame.FrontSurfaceGrip < 0.60 ||
        frame.FrontSurfaceGrip > 1.0 ||
        !std::isfinite(frame.FrontThermalGrip) || frame.FrontThermalGrip < 0.70 ||
        frame.FrontThermalGrip > 1.0)
        return false;

    if (frame.HasLoadEstimate &&
        (!std::isfinite(frame.FrontLoadFraction) ||
         frame.FrontLoadFraction < MinimumSteeringFrontLoadFraction ||
         frame.FrontLoadFraction > MaximumSteeringFrontLoadFraction))
        return false;

    return true;
}

struct BrakeReservation final
{
    bool Valid = false;
    double Usage = 0.0;
    double Remaining = 1.0;
};

BrakeReservation ReserveFrontService(const SimulationSteeringFrame& frame,
                                     int liveFrontProbes) noexcept
{
    const double capacity = frame.FrontBrakeCapacityForce;
    const double applied = frame.FrontBrakeAppliedForce;
    if (!std::isfinite(capacity) || !std::isfinite(applied) ||
        capacity < 0.0 || capacity > MaximumFrontServiceForce)
        return {};

    const double demand = std::abs(applied);
    if (!frame.HasFrontBrakeProposal)
    {
        if (frame.ServiceBrakeRequested || frame.BrakePlanFrontProbes != 0 ||
            capacity != 0.0 || demand != 0.0)
            return {};
        return {true, 0.0, 1.0};
    }
    if (frame.BrakePlanFrontProbes != liveFrontProbes ||
        (!frame.ServiceBrakeRequested && (demand != 0.0 || capacity != 0.0)) ||
        (liveFrontProbes == 0 && (demand != 0.0 || capacity != 0.0)) ||
        (capacity == 0.0 && demand != 0.0) ||
        demand > capacity + SteeringForceRoundoff)
        return {};

    // At a standstill there is no admitted service request (capacity and
    // force are zero); held pedal alone does not certify brake occupation.
    const double usage = capacity > 0.0 ? std::min(1.0, demand / capacity) : 0.0;
    const double availability = std::sqrt(std::max(0.0, (1.0 - usage) * (1.0 + usage)));
    return {true, usage, availability};
}

double FrontContactGrip(const SimulationSteeringFrame& frame, int frontProbes) noexcept
{
    const double factor = frontProbes == 2 ? 1.0 : OneSteeringWheelGripFraction;
    const double weight = frame.HasLoadEstimate
        ? frame.FrontLoadFraction : NominalSteeringFrontFraction;
    const double relativeLoad = std::min(1.0, weight / NominalSteeringFrontFraction);
    // This is for the existing yaw actuator, not another modification
    // of lateral tire-like force or the already bounded service request.
    return factor * relativeLoad * frame.FrontSurfaceGrip * frame.FrontThermalGrip;
}

struct Reattachment final
{
    double Mean = 0.0;
    double End = 0.0;
};

Reattachment ReattachToward(double last, double capacity, double duration) noexcept
{
    // Decreases apply for the entire frame; never average old authority
    // into a frame whose observed capacity no longer supports it.
    const double start = std::min(last, capacity);
    const double remaining = capacity - start;
    const double rise = GripReattachmentRisePerSecond * duration;
    if (remaining <= 0.0)
        return {capacity, capacity};
    if (rise <= remaining)
        return {start + 0.5 * rise, start + rise};
    // If the ramp reaches capacity within the interval, integrate its
    // triangular shortfall and the remaining constant part exactly.
    const double timeToCapacity = remaining / GripReattachmentRisePerSecond;
    return {std::clamp(capacity - 0.5 * remaining * (timeToCapacity / duration),
                       start, capacity), capacity};
}
} // namespace

void SimulationSteeringAuthority::Reset() noexcept
{
    Epoch = 0;
    HasEpoch = false;
    LastAuthority = 0.0;
    Last = {};
}

void SimulationSteeringAuthority::Suspend() noexcept
{
    Reset();
}

SimulationSteeringAuthorityOutput SimulationSteeringAuthority::Advance(
    const SimulationSteeringFrame& frame) noexcept
{
    const auto contact = AdmitFrontSteering(frame.Ground);
    if (!contact.Valid || !ValidSteeringCoefficients(frame))
    {
        Suspend();
        return Last;
    }
    const auto brake = ReserveFrontService(frame, contact.FrontProbes);
    if (!brake.Valid)
    {
        Suspend();
        return Last;
    }

    if (!HasEpoch || Epoch != frame.ContactEpoch)
    {
        LastAuthority = 0.0;
        Epoch = frame.ContactEpoch;
        HasEpoch = true;
    }
    SimulationSteeringAuthorityOutput next;
    next.Valid = true;
    next.FrontProbes = contact.FrontProbes;
    next.FrontBrakeUsage = brake.Usage;
    if (!contact.CanSteer)
    {
        LastAuthority = 0.0;
        next.Phase = SimulationSteeringPhase::NoFrontSupport;
        Last = next;
        return Last;
    }

    next.ContactAndGripFraction = FrontContactGrip(frame, contact.FrontProbes);
    next.UnusedBrakeAllowance = brake.Remaining;
    next.AvailableAuthority = next.ContactAndGripFraction * brake.Remaining;
    const auto reattached = ReattachToward(
        LastAuthority, next.AvailableAuthority, frame.Ground.DeltaSeconds);
    LastAuthority = reattached.End;
    next.MeanAuthority = reattached.Mean;
    next.EndAuthority = reattached.End;
    next.Phase = next.AvailableAuthority <= SteeringAuthorityEpsilon
        ? SimulationSteeringPhase::BrakeSaturated
        : next.EndAuthority + SteeringAuthorityEpsilon < next.AvailableAuthority
            ? SimulationSteeringPhase::Reattaching
            : SimulationSteeringPhase::Grounded;
    Last = next;
    return Last;
}
} // namespace latebrake
