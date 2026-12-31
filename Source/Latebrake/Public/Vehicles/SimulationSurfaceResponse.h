#pragma once

#include "Vehicles/ChassisGroundContactTraction.h"

#include <array>
#include <cstdint>

namespace latebrake
{
// WorldStatic probe locations against the authored starter road footprint.
// These are observations under the chassis, not measured wheel material,
// tread condition, normal force or suspension state.
struct SimulationSurfacePoint final
{
    bool Available = false;
    double X = 0.0;
    double Y = 0.0;
};

struct SimulationSurfaceFrame final
{
    ChassisGroundContactSample Ground{};
    std::array<SimulationSurfacePoint, 4> Points{}; // FL, FR, RL, RR
    double PlanarSpeedCmPerSecond = 0.0;
    std::uint64_t ContactEpoch = 0; // accepted pawn teleport/recovery generation
    double YawRadiansPerSecond = 0.0; // real chassis angular velocity about Z
};

enum class SurfaceTravelEvidence
{
    Unavailable,
    Baseline,
    Stationary,
    Measured,
    Discontinuity
};

struct SimulationSurfaceCorner final
{
    bool Qualified = false;
    double DistancePastPavementCm = 0.0;
    double ShoulderExposure = 0.0;
    double Pickup = 0.0; // modeled endpoint, 0 clean to 1 loaded
    double GripMultiplier = 1.0;
    double UnobservedSeconds = 0.0;
    double ObservedPlanarTravelCm = 0.0; // accepted consecutive hit-point chord
    SurfaceTravelEvidence TravelEvidence = SurfaceTravelEvidence::Unavailable;
};

struct SimulationSurfaceOutput final
{
    bool Valid = false;
    bool HasDriveContact = false;
    int QualifiedProbes = 0;
    double ShoulderFraction = 0.0;
    double MeanPickup = 0.0;
    double GripMultiplier = 1.0;
    double MotorMultiplier = 1.0;
    double FrontGripMultiplier = 1.0;
    double RearGripMultiplier = 1.0;
    double RearGripRelativeCeiling = 1.0; // never <0 or >1
    // This is a rolling-only multiplier, including observed contact
    // availability. Aerodynamic drag has a separate existing term.
    double RollingResistanceMultiplier = 0.0;
    std::array<SimulationSurfaceCorner, 4> Corners{};
};

class SimulationSurfaceResponse final
{
public:
    void Reset() noexcept;
    void Suspend() noexcept;
    SimulationSurfaceOutput Advance(const SimulationSurfaceFrame& frame) noexcept;
    const SimulationSurfaceOutput& Readout() const noexcept { return Last; }

private:
    struct CornerState final
    {
        double Pickup = 0.0;
        double UnobservedSeconds = 0.0;
        bool HasHistory = false;
        bool HasConsecutivePoint = false;
        double PreviousX = 0.0;
        double PreviousY = 0.0;
        double PreviousExposure = 0.0;
        double PreviousChassisSpeed = 0.0;
        double PreviousChassisYaw = 0.0;
    };

    std::array<CornerState, 4> State{};
    std::uint64_t Epoch = 0;
    bool HasEpoch = false;
    SimulationSurfaceOutput Last{};
};
} // namespace latebrake
