#pragma once

#include "Vehicles/BrakeRoadTangent.h"
#include "Vehicles/ChassisGroundContactTraction.h"

#include <array>
#include <cstdint>

namespace latebrake
{
struct BrakeGradeNormal final
{
    bool Available = false;
    double X = 0.0;
    double Y = 0.0;
    double Z = 0.0;
};

struct SimulationBrakeGradeFrame final
{
    ChassisGroundContactSample Ground{};
    std::array<BrakeGradeNormal, 4> Normals{}; // actual FL, FR, RL, RR traces
    double HeadingX = 1.0;
    double HeadingY = 0.0;
    double VelocityX = 0.0;
    double VelocityY = 0.0;
    double VelocityZ = 0.0;
    std::uint64_t ContactEpoch = 0;
};

enum class SimulationBrakeGradePhase
{
    Unavailable,
    InsufficientSupport,
    DisagreedSurface,
    Flat,
    Pending,
    RoadTangent
};

struct SimulationBrakeGradeOutput final
{
    bool Valid = false;
    bool UseRoadTangent = false;
    SimulationBrakeGradePhase Phase = SimulationBrakeGradePhase::Unavailable;
    int SupportingNormals = 0;
    double ConfirmedSeconds = 0.0;
    double PlanarSpeedCmPerSecond = 0.0;
    double Grade = 0.0; // rise per forward planar travel
    // Advisory only: Chaos gravity is already simulated; never add a
    // separate grade force or subtract gravity from measured evidence.
    double GravityAlongTangentCmPerSecondSquared = 0.0;
    BrakeRoadTangentOutput Tangent{};
};

class SimulationBrakeGrade final
{
public:
    void Reset() noexcept;
    void Suspend() noexcept;
    SimulationBrakeGradeOutput Advance(const SimulationBrakeGradeFrame& frame) noexcept;
    const SimulationBrakeGradeOutput& Readout() const noexcept { return Last; }

private:
    bool HasEvidence = false;
    std::uint64_t Epoch = 0;
    BrakeGradeNormal PriorPlane{};
    double PriorGrade = 0.0;
    double AgreedSeconds = 0.0;
    int ConsecutivePairs = 0;
    SimulationBrakeGradeOutput Last{};

    void ClearHistory() noexcept;
};
} // namespace latebrake
