#pragma once

#include "Vehicles/ChassisGroundContactTraction.h"

#include <cstdint>

namespace latebrake
{
// Body axis, planar world velocity and same-frame lateral force are measured
// or derived by the local Chaos pawn. No independent wheel/engine sensor.
struct SimulationSpeedSample final
{
    ChassisGroundContactSample Contact{};
    std::uint64_t ContactEpoch = 0;
    double VelocityX = 0.0;
    double VelocityY = 0.0;
    double ForwardX = 0.0;
    double ForwardY = 0.0;
    double MassKg = 0.0;
    double ForwardCapCmPerSecond = 0.0;
    double GripScale = 1.0;
    double AppliedRightForce = 0.0; // same frame, after whole-body scaling
    bool OtherLongitudinalBrake = false;
};

enum class SimulationSpeedPhase
{
    Unavailable,
    WithinLimit,
    BrakePriority,
    UnsupportedOverspeed,
    ConfirmingOverspeed,
    SoftLimiting
};

struct SimulationSpeedOutput final
{
    bool Valid = false;
    SimulationSpeedPhase Phase = SimulationSpeedPhase::Unavailable;
    double LongitudinalCmPerSecond = 0.0;
    double DirectionalCapCmPerSecond = 0.0;
    double ExcessCmPerSecond = 0.0;
    double ResidualGripLimitedDeceleration = 0.0;
    double AppliedDeceleration = 0.0;
    double ForceX = 0.0;
    double ForceY = 0.0;
};

class SimulationSpeedAuthority final
{
public:
    void Suspend() noexcept;
    SimulationSpeedOutput Advance(const SimulationSpeedSample& sample) noexcept;

private:
    bool HasEpisode = false;
    std::uint64_t Epoch = 0;
    unsigned SupportMask = 0;
    int Direction = 0;
    double PriorSpeed = 0.0;
    double PriorAxisX = 0.0;
    double PriorAxisY = 0.0;
    double EndAuthority = 0.0;
};
} // namespace latebrake
