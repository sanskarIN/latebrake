#include "AI/RivalGridStartAdmission.h"

#include "Track/CircuitStartGrid.h"

#include <cmath>
#include <limits>

namespace latebrake
{
namespace
{
constexpr double PlayerGridRadiusCm = 118.0;
constexpr double RivalExactGridRadiusCm = 6.0;
constexpr double RivalStandingGridRadiusCm = 42.0;
constexpr double PlayerYawToleranceDegrees = 15.0;
constexpr double RivalExactYawToleranceDegrees = 4.0;
constexpr double RivalStandingYawToleranceDegrees = 12.0;
constexpr double AuthoredGridZCm = 180.0;
constexpr double ExactGridHeightToleranceCm = 7.0;
constexpr double StandingGridLowestZCm = 10.0;
constexpr double StandingGridHighestZCm = 280.0;
constexpr double PlayerGridSpeedCmS = 155.0;
constexpr double ExactGridSpeedCmS = 35.0;
constexpr double StandingGridSpeedCmS = 170.0;

bool InGridSlot(const RivalStartGridBody& body, CircuitPose expected, double radius,
    double heading, double speed) noexcept
{
    if (!body.Actor || !body.Ready || !IsValidStartGridPose(body.Pose) ||
        !std::isfinite(body.Z) || !(std::hypot(body.Velocity.X, body.Velocity.Y) <= speed))
        return false;
    return std::hypot(body.Pose.Position.X - expected.Position.X,
             body.Pose.Position.Y - expected.Position.Y) <= radius &&
        std::abs(std::remainder(body.Pose.HeadingDegrees - expected.HeadingDegrees, 360.0)) <=
            heading &&
        StartGridFootprintOnPavement(body.Pose) && !StartGridFootprintTouchesBarrier(body.Pose);
}

bool SamePermit(const RivalStartGridPermit& a, const RivalStartGridPermit& b) noexcept
{
    return a.Valid() && a.Attempt == b.Attempt && a.WorldFrame == b.WorldFrame &&
        a.PlayerActor == b.PlayerActor && a.PlayerPlacement == b.PlayerPlacement;
}

bool OwnsActualCircuitGrid(const RivalStartGridRequest& request) noexcept
{
    return request.Red && request.SimulationSelected && request.RivalExpected &&
        request.CircuitReady && request.WorldFrame && request.Player.Actor && request.Player.Ready;
}
} // namespace

const char* RivalStartGridFailureName(RivalStartGridFailure failure) noexcept
{
    switch (failure)
    {
    case RivalStartGridFailure::None: return "none";
    case RivalStartGridFailure::PlayerOutsideGrid: return "local-driver-not-on-grid";
    case RivalStartGridFailure::UnsafeSlot: return "authored-rival-slot-occupied-or-unsafe";
    case RivalStartGridFailure::NoRivalActor: return "no-physical-rival-actor";
    case RivalStartGridFailure::EngineRejected: return "checked-engine-placement-rejected";
    case RivalStartGridFailure::LatePlacementTransaction: return "placement-result-outside-red-transaction";
    case RivalStartGridFailure::WrongPlacementRevision: return "no-new-verified-placement-revision";
    case RivalStartGridFailure::UnverifiedBody: return "post-placement-body-unqualified";
    case RivalStartGridFailure::LostPreGreenContinuity: return "lost-pre-green-grid-continuity";
    }
    return "unknown";
}

void RivalGridStartAdmission::Withhold(RivalStartGridFailure reason) noexcept
{
    Current = RivalStartGridState::Withheld;
    Reason = reason;
    Outstanding = {};
    AcceptedRival = {};
}

void RivalGridStartAdmission::BeginAttempt() noexcept
{
    if (Scope == std::numeric_limits<std::uint64_t>::max())
    {
        Withhold(RivalStartGridFailure::LostPreGreenContinuity);
        return;
    }
    ++Scope;
    Current = RivalStartGridState::Unobserved;
    Reason = RivalStartGridFailure::None;
    Outstanding = {};
    AcceptedRival = {};
}

RivalStartGridPermit RivalGridStartAdmission::Open(const RivalStartGridRequest& s) noexcept
{
    if (!Scope || Current != RivalStartGridState::Unobserved || !OwnsActualCircuitGrid(s))
        return {};

    if (!InGridSlot(s.Player, PlayerStart, PlayerGridRadiusCm,
            PlayerYawToleranceDegrees, PlayerGridSpeedCmS) ||
        s.Player.Z < StandingGridLowestZCm || s.Player.Z > StandingGridHighestZCm)
    {
        Withhold(RivalStartGridFailure::PlayerOutsideGrid);
        return {};
    }
    if (!StartGridFootprintOnPavement(RivalStart) || StartGridFootprintTouchesBarrier(RivalStart) ||
        StartGridFootprintsOverlap(RivalStart, s.Player.Pose))
    {
        Withhold(RivalStartGridFailure::UnsafeSlot);
        return {};
    }

    // A genuine attempt can authorize exactly one synchronous engine
    // transaction. A placement call is never scheduled after green.
    Outstanding = {Scope, s.WorldFrame, s.Player.Actor, s.Player.Placement};
    Current = RivalStartGridState::PlacementOpen;
    return Outstanding;
}

bool RivalGridStartAdmission::Complete(const RivalStartGridProof& proof) noexcept
{
    if (Current != RivalStartGridState::PlacementOpen || !SamePermit(Outstanding, proof.Permit))
        return false;
    if (!proof.StillRed || proof.ProofFrame != Outstanding.WorldFrame)
    {
        Withhold(RivalStartGridFailure::LatePlacementTransaction);
        return false;
    }
    if (!proof.Rival.Actor || proof.Rival.Actor == Outstanding.PlayerActor)
    {
        Withhold(RivalStartGridFailure::NoRivalActor);
        return false;
    }
    if (!proof.EngineVerified)
    {
        Withhold(RivalStartGridFailure::EngineRejected);
        return false;
    }
    if (!proof.Rival.Placement || proof.Rival.Placement <= proof.RivalPlacementBefore)
    {
        Withhold(RivalStartGridFailure::WrongPlacementRevision);
        return false;
    }
    if (!InGridSlot(proof.Rival, RivalStart, RivalExactGridRadiusCm,
            RivalExactYawToleranceDegrees, ExactGridSpeedCmS) ||
        std::abs(proof.Rival.Z - AuthoredGridZCm) > ExactGridHeightToleranceCm)
    {
        Withhold(RivalStartGridFailure::UnverifiedBody);
        return false;
    }

    AcceptedRival = proof.Rival;
    Current = RivalStartGridState::Verified;
    Reason = RivalStartGridFailure::None;
    return true;
}

bool RivalGridStartAdmission::KeepBeforeGreen(const RivalStartGridRequest& request,
    const RivalStartGridBody& rival) noexcept
{
    if (Current != RivalStartGridState::Verified)
        return false;
    // Once green is real, this check is retired. Normal racing and signed
    // recovery placements after GO are intentionally outside its mandate.
    if (!request.Red)
        return true;
    if (!OwnsActualCircuitGrid(request) || request.WorldFrame < Outstanding.WorldFrame ||
        request.Player.Actor != Outstanding.PlayerActor ||
        request.Player.Placement != Outstanding.PlayerPlacement ||
        rival.Actor != AcceptedRival.Actor || rival.Placement != AcceptedRival.Placement ||
        !InGridSlot(request.Player, PlayerStart, PlayerGridRadiusCm,
            PlayerYawToleranceDegrees, PlayerGridSpeedCmS) ||
        request.Player.Z < StandingGridLowestZCm || request.Player.Z > StandingGridHighestZCm ||
        !InGridSlot(rival, RivalStart, RivalStandingGridRadiusCm,
            RivalStandingYawToleranceDegrees, StandingGridSpeedCmS) ||
        rival.Z < StandingGridLowestZCm || rival.Z > StandingGridHighestZCm ||
        StartGridFootprintsOverlap(rival.Pose, request.Player.Pose))
    {
        Withhold(RivalStartGridFailure::LostPreGreenContinuity);
        return false;
    }
    return true;
}
} // namespace latebrake
