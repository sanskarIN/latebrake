#pragma once

#include "AI/RivalPilot.h"
#include "Track/CircuitLayout.h"

namespace latebrake
{
// Engine-neutral pace ceiling for the one live Simulation rival. The
// preview may reduce propulsion or request braking, but never chooses
// a line, moves a gate, advances a lap, or claims measured tire force.
enum class RoutePaceStatus
{
    LegacyMode,
    InvalidObservation,
    OutsideSupportedGeometry,
    Applied
};

enum class RoutePaceConstraint
{
    None,
    CurrentBend,
    FollowingBend,
    PreviousBendExit
};

struct RivalRoutePaceSample
{
    int NextGate = -1;
    CircuitPose Pose{};
    double ForwardSpeed = 0.0;
    double PlanarSpeed = 0.0;
    double FrameSeconds = 0.0;
    double SafeDeceleration = 0.0;
    double LateralGripFraction = 0.0;
    bool Simulation = false;
    bool PhysicsReady = false;
};

struct RivalRoutePaceDecision
{
    PilotCommand Command{};
    RoutePaceStatus Status = RoutePaceStatus::InvalidObservation;
    RoutePaceConstraint Limiting = RoutePaceConstraint::None;
    double Ceiling = 0.0;
    double CurrentBend = 0.0;
    double FollowingBend = 0.0;
    double PreviousBendExit = 0.0;
};

class RivalRoutePacePreview final
{
public:
    static constexpr double ExitBlendDistanceCm = 960.0;
    static constexpr double ReleaseDwellSeconds = .22;
    static constexpr double RisePerSecond = 380.0;

    void Reset() noexcept;
    RivalRoutePaceDecision Apply(PilotCommand command,
        const RivalRoutePaceSample& s) noexcept;

private:
    int LastGate = -1;
    bool HasCeiling = false;
    double AppliedCeiling = 0.0;
    double StableReleaseSeconds = 0.0;
};
} // namespace latebrake
