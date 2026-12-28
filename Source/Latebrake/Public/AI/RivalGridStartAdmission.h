#pragma once

#include "Track/CircuitLayout.h"

#include <cstdint>

namespace latebrake
{
struct RivalStartGridBody final
{
    std::uint64_t Actor = 0;
    std::uint64_t Placement = 0;
    CircuitPose Pose{};
    double Z = 0.0;
    CircuitPoint Velocity{};
    bool Ready = false;
};

struct RivalStartGridRequest final
{
    std::uint64_t WorldFrame = 0;
    RivalStartGridBody Player{};
    bool Red = false;
    bool SimulationSelected = false;
    bool RivalExpected = false;
    bool CircuitReady = false;
};

enum class RivalStartGridState
{
    Unobserved, PlacementOpen, Verified, Withheld
};

enum class RivalStartGridFailure
{
    None,
    PlayerOutsideGrid,
    UnsafeSlot,
    NoRivalActor,
    EngineRejected,
    LatePlacementTransaction,
    WrongPlacementRevision,
    UnverifiedBody,
    LostPreGreenContinuity
};

struct RivalStartGridPermit final
{
    std::uint64_t Attempt = 0;
    std::uint64_t WorldFrame = 0;
    std::uint64_t PlayerActor = 0;
    std::uint64_t PlayerPlacement = 0;
    bool Valid() const noexcept { return Attempt != 0; }
};

struct RivalStartGridProof final
{
    RivalStartGridPermit Permit{};
    RivalStartGridBody Rival{};
    std::uint64_t RivalPlacementBefore = 0;
    bool EngineVerified = false;
    std::uint64_t ProofFrame = 0;
    bool StillRed = false;
};

const char* RivalStartGridFailureName(RivalStartGridFailure failure) noexcept;

// Private experimental-rival admission. The GameMode's human start guard,
// clock, gates, and finish logic do not consume the decision or its enums.
class RivalGridStartAdmission final
{
public:
    void BeginAttempt() noexcept;
    RivalStartGridPermit Open(const RivalStartGridRequest& request) noexcept;
    bool Complete(const RivalStartGridProof& proof) noexcept;
    bool KeepBeforeGreen(const RivalStartGridRequest& request,
                         const RivalStartGridBody& observedRival) noexcept;

    RivalStartGridState State() const noexcept { return Current; }
    RivalStartGridFailure Failure() const noexcept { return Reason; }

private:
    void Withhold(RivalStartGridFailure failure) noexcept;

    std::uint64_t Scope = 0;
    RivalStartGridState Current = RivalStartGridState::Unobserved;
    RivalStartGridFailure Reason = RivalStartGridFailure::None;
    RivalStartGridPermit Outstanding{};
    RivalStartGridBody AcceptedRival{};
};
} // namespace latebrake
