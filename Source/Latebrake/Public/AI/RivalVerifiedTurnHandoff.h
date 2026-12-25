#pragma once

#include "Track/CircuitLayout.h"

namespace latebrake
{
enum class TurnHandoffStatus
{
    Legacy, Inactive, Unavailable, Observing, Guiding,
    ConfirmingExit, TrafficBlocked, Released, Expired
};

struct RivalTurnHandoffSample final
{
    int NextGate = -1;
    CircuitPose Rival{};
    CircuitPose Player{};
    CircuitPoint RivalVelocity{};
    CircuitPoint PlayerVelocity{};
    double FrameSeconds = 0.0;
    int AcceptedGroundProbes = 0;
    bool Simulation = false;
    bool MeasuredPavedSupport = false;
    bool TrafficObservationReady = false;
};

struct RivalTurnHandoffDecision final
{
    CircuitPoint Aim{};
    TurnHandoffStatus Status = TurnHandoffStatus::Inactive;
    double ThrottleCeiling = 1.0;
    double OutgoingProgressCm = 0.0;
    double ExitEvidenceSeconds = 0.0;

    bool UsesAim() const noexcept { return Status == TurnHandoffStatus::Guiding; }
    bool OwnsTransition() const noexcept
    {
        return UsesAim() || Status == TurnHandoffStatus::ConfirmingExit;
    }
};

// An advisory junction transition after an authoritative rival gate.
// It cannot accept gates, grant an overtake, or alter either actor's state.
class RivalVerifiedTurnHandoff final
{
public:
    static constexpr double MaximumSeconds = 1.30;
    static constexpr double ExitConfirmSeconds = 0.12;
    static constexpr double MinimumExitProgressCm = 250.0;

    void Reset() noexcept;
    void OnVerifiedGate(int crossed, int verifiedNext) noexcept;
    RivalTurnHandoffDecision Observe(const RivalTurnHandoffSample& sample) noexcept;

private:
    int Crossed = -1;
    int Outgoing = -1;
    bool HasPrior = false;
    double Elapsed = 0.0;
    double ExitEvidence = 0.0;
    CircuitPoint PriorCenter{};
    CircuitPoint PriorVelocity{};
};
} // namespace latebrake
