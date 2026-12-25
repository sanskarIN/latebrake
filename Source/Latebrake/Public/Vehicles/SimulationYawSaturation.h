#pragma once

#include "Vehicles/ChassisGroundContactTraction.h"

#include <cstdint>

namespace latebrake
{
struct SimulationYawSaturationSample final
{
    ChassisGroundContactSample Contact{};
    std::uint64_t ContactEpoch = 0;
    double LongitudinalCmPerSecond = 0.0;
    double LateralCmPerSecond = 0.0;
    double YawRadiansPerSecond = 0.0;
    double MassKg = 0.0;
    double TargetYawRadiansPerSecond = 0.0;
    double ExistingYawTorque = 0.0;
    // Both use the existing unscaled common chassis/contact convention.
    // The actual dispatch applies the same whole-body contact scale once.
    double LateralAvailabilityCmPerSecondSquared = 0.0;
    double PlannedRightForce = 0.0;
    bool LateralRequestGripLimited = false;
    bool FrontAuthorityAdmitted = false;
    bool BrakePriority = false;
};

enum class SimulationYawSaturationPhase
{
    Unavailable,
    Bypassed,
    Observing,
    Trimming,
    Releasing
};

struct SimulationYawSaturationFrame final
{
    bool EvidenceValid = false;
    SimulationYawSaturationPhase Phase = SimulationYawSaturationPhase::Unavailable;
    double YawDriveScale = 1.0;
    double LateralUtilization = 0.0;
    double SlipRatio = 0.0;
    double EndTrimEvidence = 0.0;
};

// Restricts only already-planned steering torque that would add to the
// measured current rotation. This does not estimate individual tire slip,
// invent a counter-steer input, or own any chassis/brake actuator.
class SimulationYawSaturation final
{
public:
    SimulationYawSaturationFrame Advance(const SimulationYawSaturationSample& sample) noexcept;
    void Suspend() noexcept;

private:
    bool HasEndpoint = false;
    std::uint64_t Epoch = 0;
    unsigned SupportMask = 0;
    int TravelDirection = 0;
    int YawDirection = 0;
    int SlipSide = 0;
    double PriorSlipRatio = 0.0;
    double PriorYaw = 0.0;
    double TrimEvidence = 0.0;
};
} // namespace latebrake
