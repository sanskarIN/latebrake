#pragma once

#include "AI/RivalPilot.h"

#include <cstdint>

namespace latebrake
{
enum class RivalLandingPhase
{
    Legacy,
    Unavailable,
    Grounded,
    PossibleFlight,
    NeutralInFlight,
    Settling,
    ProgressiveReturn,
    Expired
};

struct RivalLandingObservation final
{
    std::uint64_t WorldFrame = 0;
    std::uint64_t RivalPlacement = 0;
    double FrameSeconds = 0.0;
    double WorldZCm = 0.0;
    double VerticalSpeedCmS = 0.0;
    int AcceptedProbes = 0;
    int ContactTractionPercent = 0;
    bool Simulation = false;
    bool PhysicsReady = false;
    bool ContactSampleLive = false;
};

struct RivalLandingDecision final
{
    PilotCommand Command{};
    RivalLandingPhase Phase = RivalLandingPhase::Unavailable;
    double PositiveThrottleMemoryCeiling = 1.0;
};

// Uses prior accepted physical probes and current body motion to avoid
// stale drive torque on the first base tick that reacquires ground contact.
// No steer, brake, position, recovery, collision force or scoring authority.
class RivalLandingHandback final
{
public:
    static constexpr double StableBeforeFlightSeconds = 0.09;
    static constexpr double FlightProofSeconds = 0.075;
    static constexpr double LandingSettleSeconds = 0.12;
    static constexpr double ThrottleReturnSeconds = 0.60;
    static constexpr double MaximumEventSeconds = 2.20;
    static constexpr unsigned MinimumLandingFrames = 3;

    void Reset() noexcept;
    RivalLandingDecision Apply(PilotCommand command,
        const RivalLandingObservation& observation) noexcept;

private:
    void ForgetEvent() noexcept;
    bool AcceptInput(const RivalLandingObservation& observation) noexcept;

    std::uint64_t LastWorldFrame = 0;
    std::uint64_t Placement = 0;
    bool HasBaseline = false;
    bool ObservedFlight = false;
    bool Exhausted = false;
    unsigned FlightFrames = 0;
    unsigned SettleFrames = 0;
    double LastZ = 0.0;
    double LastVerticalSpeed = 0.0;
    double FlightOriginZ = 0.0;
    double PeakVerticalSpeed = 0.0;
    double GroundTime = 0.0;
    double FlightTime = 0.0;
    double EventTime = 0.0;
    double SettleTime = 0.0;
    double RestoreTime = 0.0;
};
} // namespace latebrake
