#include "Vehicles/VehicleTractionStabilitySolver.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
double ExponentialStep(double current, double target, double dt, double tau) noexcept
{
    if (tau <= 0.0 || dt <= 0.0)
    {
        return target;
    }
    const double alpha = -std::expm1(-dt / tau);
    return current + (target - current) * std::clamp(alpha, 0.0, 1.0);
}

bool ValidFrame(const VehicleTractionFrame& f) noexcept
{
    return std::isfinite(f.DeltaSeconds) &&
           f.DeltaSeconds > 0.0 &&
           f.DeltaSeconds <= MaxBrakeFrameSeconds &&
           std::isfinite(f.MassKg) &&
           f.MassKg >= 100.0 &&
           f.MassKg <= 15000.0 &&
           std::isfinite(f.ForwardCmPerSecond) &&
           std::abs(f.ForwardCmPerSecond) <= MaximumBrakeSpeedCmPerSecond &&
           std::isfinite(f.LateralCmPerSecond) &&
           std::abs(f.LateralCmPerSecond) <= 15000.0 &&
           std::isfinite(f.ThrottleInput) &&
           std::abs(f.ThrottleInput) <= 1.0 &&
           std::isfinite(f.SteeringInput) &&
           std::abs(f.SteeringInput) <= 1.0 &&
           std::isfinite(f.RequestedMotorForceMagnitude) &&
           f.RequestedMotorForceMagnitude >= 0.0 &&
           f.RequestedMotorForceMagnitude <=
               VehicleTractionStabilitySolver::MaximumMotorForceRequest &&
           std::isfinite(f.SlipDampingRatePerSecond) &&
           f.SlipDampingRatePerSecond >= 0.0 &&
           f.SlipDampingRatePerSecond <= 50.0 &&
           std::isfinite(f.TireGripMultiplier) &&
           f.TireGripMultiplier >= 0.05 &&
           f.TireGripMultiplier <= 2.0 &&
           std::isfinite(f.DamageGripMultiplier) &&
           f.DamageGripMultiplier >= 0.05 &&
           f.DamageGripMultiplier <= 2.0 &&
           std::isfinite(f.ServiceBrakeHeatMultiplier) &&
           f.ServiceBrakeHeatMultiplier >= 0.05 &&
           f.ServiceBrakeHeatMultiplier <= 1.0 &&
           std::isfinite(f.ContactTractionScale) &&
           f.ContactTractionScale >= 0.0 &&
           f.ContactTractionScale <= 1.0 &&
           std::isfinite(f.RearSupportFraction) &&
           f.RearSupportFraction >= 0.0 &&
           f.RearSupportFraction <= 1.0;
}
} // namespace

double VehicleTractionStabilitySolver::NominalSurfaceGrip(
    VehicleSurfaceKind surface) noexcept
{
    switch (surface)
    {
    case VehicleSurfaceKind::DryAsphalt:
        return 1.00;
    case VehicleSurfaceKind::DampAsphalt:
        return 0.86;
    case VehicleSurfaceKind::WetAsphalt:
        return 0.72;
    case VehicleSurfaceKind::Curb:
        return 0.82;
    case VehicleSurfaceKind::Gravel:
        return 0.56;
    case VehicleSurfaceKind::Grass:
        return 0.48;
    }
    return 0.48;
}

void VehicleTractionStabilitySolver::Reset() noexcept
{
    HasHistory = false;
    LastEpoch = 0;
    BlendedSurfaceGrip = 1.0;
    FilteredFrontNormal = StaticFrontNormalFraction;
    Last = {};
}

void VehicleTractionStabilitySolver::Suspend() noexcept
{
    HasHistory = false;
    BlendedSurfaceGrip = 1.0;
    FilteredFrontNormal = StaticFrontNormalFraction;
    Last = {};
}

VehicleTractionOutput VehicleTractionStabilitySolver::Advance(
    const VehicleTractionFrame& frame) noexcept
{
    if (!ValidFrame(frame))
    {
        Suspend();
        return Last;
    }

    const double targetSurfaceGrip = NominalSurfaceGrip(frame.Surface);
    bool recoveredFromDiscontinuity = false;
    if (!HasHistory || frame.ContinuityEpoch != LastEpoch)
    {
        recoveredFromDiscontinuity = HasHistory;
        BlendedSurfaceGrip = targetSurfaceGrip;
        FilteredFrontNormal = StaticFrontNormalFraction;
        LastEpoch = frame.ContinuityEpoch;
        HasHistory = true;
    }
    else
    {
        if (targetSurfaceGrip < BlendedSurfaceGrip)
        {
            BlendedSurfaceGrip = ExponentialStep(
                BlendedSurfaceGrip, targetSurfaceGrip,
                frame.DeltaSeconds, SurfaceBlendTimeConstantSeconds * 0.45);
        }
        else
        {
            BlendedSurfaceGrip = ExponentialStep(
                BlendedSurfaceGrip, targetSurfaceGrip,
                frame.DeltaSeconds, SurfaceBlendTimeConstantSeconds);
        }
    }
    BlendedSurfaceGrip = std::clamp(BlendedSurfaceGrip, 0.05, 1.0);

    const double speed = frame.ForwardCmPerSecond;
    const bool wantsForward = frame.ThrottleInput > NeutralThrottleDeadzone;
    const bool wantsReverse = frame.ThrottleInput < -NeutralThrottleDeadzone;
    const bool opposingDirection =
        (wantsReverse &&
         speed > AutomaticTransmission::DirectionChangeThresholdCmPerSecond) ||
        (wantsForward &&
         speed < -AutomaticTransmission::DirectionChangeThresholdCmPerSecond);

    TransmissionInterlockState interlock = TransmissionInterlockState::NeutralCoast;
    bool brakeForOpposition = false;
    bool allowPropulsion = false;
    double propulsionDirectionSign = 0.0;

    if (opposingDirection)
    {
        interlock = TransmissionInterlockState::OpposingDirectionBraking;
        brakeForOpposition = true;
    }
    else if (!frame.Transmission.Valid || frame.Transmission.Gear == 0)
    {
        interlock = TransmissionInterlockState::NeutralCoast;
    }
    else if (frame.Transmission.Shifting)
    {
        interlock = TransmissionInterlockState::ShiftCut;
    }
    else if (wantsForward && frame.Transmission.Gear >= 1 &&
             !frame.ServiceBrakeHeld && !frame.HandbrakeHeld)
    {
        interlock = TransmissionInterlockState::ForwardDrive;
        allowPropulsion = true;
        propulsionDirectionSign = 1.0;
    }
    else if (wantsReverse && frame.Transmission.Gear == -1 &&
             !frame.ServiceBrakeHeld && !frame.HandbrakeHeld)
    {
        interlock = TransmissionInterlockState::ReverseDrive;
        allowPropulsion = true;
        propulsionDirectionSign = -1.0;
    }

    const GripLimitedBrakingOutput braking = CalculateGripLimitedBraking({
        frame.DeltaSeconds,
        frame.ForwardCmPerSecond,
        frame.MassKg,
        frame.ServiceBrakeHeld || brakeForOpposition,
        frame.HandbrakeHeld,
        frame.ArcadeHandling,
        BlendedSurfaceGrip,
        frame.TireGripMultiplier,
        frame.DamageGripMultiplier,
        frame.ServiceBrakeHeatMultiplier
    });
    if (!braking.Valid)
    {
        Suspend();
        return Last;
    }

    const double effectiveGrip = std::clamp(
        BlendedSurfaceGrip * frame.TireGripMultiplier * frame.DamageGripMultiplier,
        0.05, 2.0);
    const double contactScale = frame.ContactTractionScale;
    const double brakeForce = braking.ForwardForce * contactScale;
    const double brakeDecel = braking.DecelerationCmPerSecondSquared * contactScale;

    const LateralGripOutput lateral = CalculateLateralGripForce({
        frame.DeltaSeconds,
        frame.LateralCmPerSecond,
        frame.MassKg,
        frame.SlipDampingRatePerSecond,
        effectiveGrip,
        braking.DecelerationCmPerSecondSquared,
        frame.ArcadeHandling,
        frame.HandbrakeHeld
    });
    if (!lateral.Valid)
    {
        Suspend();
        return Last;
    }
    const double lateralForce = lateral.RightForce * contactScale;
    const double lateralDecel = lateral.AppliedLateralDeceleration * contactScale;

    double requestedSignedMotorForce = 0.0;
    if (allowPropulsion && frame.RequestedMotorForceMagnitude > 0.0)
    {
        const double throttleMag = std::abs(frame.ThrottleInput);
        const double gearFactor = std::clamp(
            frame.Transmission.PropulsionFactor, 0.0, 1.0);
        const double steerDemand = std::abs(frame.SteeringInput);
        const double lowGripSteerFactor =
            1.0 - 0.18 * steerDemand * std::clamp(1.0 - BlendedSurfaceGrip, 0.0, 1.0);
        requestedSignedMotorForce = propulsionDirectionSign *
            frame.RequestedMotorForceMagnitude * throttleMag * gearFactor *
            lowGripSteerFactor;
    }

    const double priorRearNormal = 1.0 - FilteredFrontNormal;
    const double rearSupportLimit = std::min(
        contactScale,
        contactScale * frame.RearSupportFraction *
            std::clamp(priorRearNormal / (1.0 - StaticFrontNormalFraction), 0.5, 1.25));

    const TractionLimitedPropulsionOutput propulsion =
        CalculateTractionLimitedPropulsion({
            frame.DeltaSeconds,
            frame.MassKg,
            requestedSignedMotorForce,
            lateralForce,
            effectiveGrip,
            contactScale,
            std::clamp(rearSupportLimit, 0.0, contactScale),
            frame.ArcadeHandling
        });
    if (!propulsion.Valid)
    {
        Suspend();
        return Last;
    }

    const double longitudinalForce =
        (frame.ServiceBrakeHeld || frame.HandbrakeHeld || brakeForOpposition)
            ? brakeForce
            : propulsion.ForwardForce;

    const double admittedLongAccel = longitudinalForce / frame.MassKg;
    const double targetFrontNormal = std::clamp(
        StaticFrontNormalFraction -
            admittedLongAccel * LoadTransferSensitivityPerCmS2,
        MinimumAxleNormalFraction,
        MaximumAxleNormalFraction);
    FilteredFrontNormal = std::clamp(
        ExponentialStep(FilteredFrontNormal, targetFrontNormal,
            frame.DeltaSeconds, LoadTransferTimeConstantSeconds),
        MinimumAxleNormalFraction,
        MaximumAxleNormalFraction);

    const double combinedBudget =
        (frame.ArcadeHandling ? ArcadeCombinedGripBudget
                              : SimulationCombinedGripBudget) *
        effectiveGrip * contactScale;
    const double combinedAccel = std::hypot(
        std::abs(admittedLongAccel),
        std::abs(lateralForce) / frame.MassKg);

    Last = {
        true,
        interlock,
        longitudinalForce,
        lateralForce,
        BlendedSurfaceGrip,
        effectiveGrip,
        FilteredFrontNormal,
        1.0 - FilteredFrontNormal,
        brakeDecel,
        lateralDecel,
        propulsion.ForceScale,
        combinedAccel,
        combinedBudget,
        lateral.GripLimited || propulsion.GripLimited,
        recoveredFromDiscontinuity
    };
    return Last;
}
} // namespace latebrake
