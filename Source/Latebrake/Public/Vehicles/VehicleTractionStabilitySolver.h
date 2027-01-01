#pragma once

#include "Vehicles/AutomaticTransmission.h"
#include "Vehicles/GripLimitedBraking.h"
#include "Vehicles/LateralGripBudget.h"
#include "Vehicles/TractionLimitedPropulsion.h"

#include <cstdint>

namespace latebrake
{
enum class VehicleSurfaceKind : std::uint8_t
{
    DryAsphalt,
    DampAsphalt,
    WetAsphalt,
    Curb,
    Gravel,
    Grass
};

enum class TransmissionInterlockState : std::uint8_t
{
    Unavailable,
    NeutralCoast,
    ShiftCut,
    OpposingDirectionBraking,
    ForwardDrive,
    ReverseDrive
};

struct VehicleTractionFrame final
{
    double DeltaSeconds = 0.0;
    double MassKg = 0.0;
    double ForwardCmPerSecond = 0.0;
    double LateralCmPerSecond = 0.0;
    double ThrottleInput = 0.0;
    double SteeringInput = 0.0;
    bool ServiceBrakeHeld = false;
    bool HandbrakeHeld = false;
    bool ArcadeHandling = true;
    double RequestedMotorForceMagnitude = 0.0;
    double SlipDampingRatePerSecond = 6.5;
    double TireGripMultiplier = 1.0;
    double DamageGripMultiplier = 1.0;
    double ServiceBrakeHeatMultiplier = 1.0;
    double ContactTractionScale = 1.0;
    double RearSupportFraction = 1.0;
    VehicleSurfaceKind Surface = VehicleSurfaceKind::DryAsphalt;
    AutomaticTransmissionState Transmission{};
    std::uint64_t ContinuityEpoch = 0;
};

struct VehicleTractionOutput final
{
    bool Valid = false;
    TransmissionInterlockState Interlock = TransmissionInterlockState::Unavailable;
    double LongitudinalForce = 0.0;
    double LateralForce = 0.0;
    double EffectiveSurfaceGrip = 0.0;
    double EffectiveCombinedGrip = 0.0;
    double FrontNormalFraction = 0.5;
    double RearNormalFraction = 0.5;
    double BrakingDecelerationCmPerSecondSquared = 0.0;
    double LateralDecelerationCmPerSecondSquared = 0.0;
    double PropulsionForceScale = 0.0;
    double CombinedAccelerationCmPerSecondSquared = 0.0;
    double CombinedBudgetCmPerSecondSquared = 0.0;
    bool FrictionCircleLimited = false;
    bool RecoveredFromDiscontinuity = false;
};

class VehicleTractionStabilitySolver final
{
public:
    static constexpr double StaticFrontNormalFraction = 0.52;
    static constexpr double MinimumAxleNormalFraction = 0.20;
    static constexpr double MaximumAxleNormalFraction = 0.80;
    static constexpr double SurfaceBlendTimeConstantSeconds = 0.14;
    static constexpr double LoadTransferTimeConstantSeconds = 0.12;
    static constexpr double LoadTransferSensitivityPerCmS2 = 0.00018;
    static constexpr double NeutralThrottleDeadzone = 0.05;
    static constexpr double MaximumMotorForceRequest = 1.0e8;

    static double NominalSurfaceGrip(VehicleSurfaceKind surface) noexcept;

    void Reset() noexcept;
    void Suspend() noexcept;

    VehicleTractionOutput Advance(const VehicleTractionFrame& frame) noexcept;
    const VehicleTractionOutput& LastOutput() const noexcept { return Last; }
    bool HasContinuity() const noexcept { return HasHistory; }

private:
    bool HasHistory = false;
    std::uint64_t LastEpoch = 0;
    double BlendedSurfaceGrip = 1.0;
    double FilteredFrontNormal = StaticFrontNormalFraction;
    VehicleTractionOutput Last{};
};
} // namespace latebrake
