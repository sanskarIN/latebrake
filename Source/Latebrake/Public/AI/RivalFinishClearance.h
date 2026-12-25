#pragma once

#include "Track/CircuitLayout.h"

#include <cstdint>

namespace latebrake
{
enum class RivalFinishClearanceStatus
{
    Legacy, Inactive, RaceClosed, Unavailable, CorridorUnavailable,
    NoClosingPlayer, InsufficientStoppingRunway, Coasting, Cleared, Expired
};

struct RivalFinishClearanceSample final
{
    CircuitPose Rival{};
    CircuitPose Player{};
    CircuitPoint RivalVelocity{};
    CircuitPoint PlayerVelocity{};
    double FrameSeconds = 0.0;
    double MeasuredDecelerationCmS2 = 0.0;
    std::uint64_t RivalPlacement = 0;
    std::uint64_t PlayerActor = 0;
    std::uint64_t PlayerPlacement = 0;
    bool Simulation = false;
    bool RaceStillOpen = false;
    bool RivalOwnRouteComplete = false;
    bool PavedPhysicsReady = false;
    bool PlayerReady = false;
};

struct RivalFinishClearanceDecision final
{
    RivalFinishClearanceStatus Status = RivalFinishClearanceStatus::Inactive;
    bool Brake = true;
    double PlaneProgressCm = 0.0;
    double StoppingReserveCm = 0.0;
};

// Optional zero-motor, zero-steering clearance of a verified finish plane.
// It accepts no gate, awards no timing and never extends a completed race.
class RivalFinishClearance final
{
public:
    static constexpr double MaximumCoastSeconds = 0.55;
    static constexpr double ClearPlaneProgressCm = 270.0;

    void Reset() noexcept;
    void BeginAtVerifiedFinish(int gate) noexcept;
    bool Active() const noexcept { return Gate >= 0; }
    int FinishGate() const noexcept { return Gate; }
    RivalFinishClearanceDecision Observe(const RivalFinishClearanceSample& sample) noexcept;

private:
    int Gate = -1;
    double Elapsed = 0.0;
    bool HasBaseline = false;
    std::uint64_t RivalPlacement = 0;
    std::uint64_t PlayerActor = 0;
    std::uint64_t PlayerPlacement = 0;
    CircuitPoint PriorCenter{};
    CircuitPoint PriorVelocity{};
};
} // namespace latebrake
