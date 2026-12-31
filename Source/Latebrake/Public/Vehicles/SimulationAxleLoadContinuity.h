#pragma once

#include "Vehicles/LongitudinalLoadTransfer.h"

#include <array>
#include <cstdint>

namespace latebrake
{
struct SimulationAxleLoadSample final
{
    ChassisGroundContactSample Ground{};
    std::uint64_t PlacementEpoch = 0;
    double VelocityX = 0.0;
    double VelocityY = 0.0;
    double ForwardX = 1.0;
    double ForwardY = 0.0;
};

enum class SimulationAxleLoadPhase
{
    Invalid,
    UnsupportedRear,
    PartialContact,
    Reacquiring,
    Tracking
};

struct SimulationAxleLoadFrame final
{
    bool Valid = false;
    SimulationAxleLoadPhase Phase = SimulationAxleLoadPhase::Invalid;
    LongitudinalTransferOutput Transfer{};
    double FullSupportSeconds = 0.0;
    // Last admitted limiting fraction when the mirrored load estimate is
    // withheld. At most 1; still needs real current rear/whole-body contact.
    double ConservativeRearFraction = 1.0;
};

// An observer admission/continuity wrapper, not a suspension solver.
// Tire, steering and brakes receive only fresh estimates. During a brief
// interruption we may keep a restrictive rear cap, never stale axle loads.
class SimulationAxleLoadContinuity final
{
public:
    SimulationAxleLoadFrame Advance(const SimulationAxleLoadSample& sample) noexcept;
    void Suspend() noexcept;
    void Reset() noexcept { Suspend(); }

private:
    struct Evidence final
    {
        double VelocityX = 0.0;
        double VelocityY = 0.0;
        double ForwardX = 1.0;
        double ForwardY = 0.0;
        double VerticalSpeed = 0.0;
        std::array<double, 4> ProbeDepths{};
    };

    static bool Consecutive(const Evidence& previous, const Evidence& current,
        double dt) noexcept;
    void BreakSamplePair() noexcept;
    double AdvanceRearCeiling(bool fresh, double target, double dt) noexcept;

    LongitudinalLoadTransfer MeasuredTransfer;
    bool HasEpoch = false;
    std::uint64_t Epoch = 0;
    bool HasFullEndpoint = false;
    Evidence LastFull{};
    double FullSupportSeconds = 0.0;
    bool PublishedLastFrame = false;
    bool HasShadow = false;
    double LastAppliedRearFraction = 1.0;
    double ShadowRearFraction = 1.0;
    double IncompleteSeconds = 0.0;
};
} // namespace latebrake
