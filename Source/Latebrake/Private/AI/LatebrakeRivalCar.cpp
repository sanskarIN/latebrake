#include "AI/LatebrakeRivalCar.h"

#include "AI/RivalPilot.h"
#include "AI/RivalGateRunThrough.h"
#include "AI/RivalCornerAnticipation.h"
#include "AI/RivalCornerBrakeEnvelope.h"
#include "AI/RivalTrafficAwareness.h"
#include "AI/RivalYawRateSteering.h"
#include "AI/RivalPassTrafficResolution.h"
#include "AI/RivalEngineHeatPace.h"
#include "AI/RivalDriveReadiness.h"
#include "AI/FleetLineAim.h"
#include "AI/SingleRivalRecoverySelection.h"
#include "Track/CircuitLayout.h"
#include "Components/StaticMeshComponent.h"
#include "CoreGlobals.h"
#include "Engine/World.h"
#include "Game/LatebrakeRaceGameMode.h"
#include "Kismet/GameplayStatics.h"

#include <algorithm>

#if !UE_BUILD_SHIPPING
DEFINE_LOG_CATEGORY_STATIC(LogLatebrakeRivalStrategy, Log, All);
#endif

ALatebrakeRivalCar::ALatebrakeRivalCar()
{
    PrimaryActorTick.bCanEverTick = true;
    AutoPossessPlayer = EAutoReceiveInput::Disabled;
}

void ALatebrakeRivalCar::ResetOpponentTrafficMemory()
{
    // No changes to the rival's own gate trace, route credit, recovery
    // ledger, or grip/rejoin state follow from moving a different car.
    FollowingBrakeHold.Reset();
    StraightPassAssist.Reset();
    PassReturn.Reset();
    LocalHeadway.Reset();
    PassIntent.Reset();
    PitMergeCourtesy.Reset();
    BendLineStrategy.Reset();
}

void ALatebrakeRivalCar::ApplyDriverHandlingTransition(
    latebrake::RivalHandlingTransition Transition)
{
    if (Transition == latebrake::RivalHandlingTransition::EnterSimulation)
    {
        SelectSimulation();
    }
    else if (Transition == latebrake::RivalHandlingTransition::ReturnToArcade)
    {
        SelectArcade();
    }
    else
    {
        return;
    }

    // Clear mode-dependent commands without reconfiguring route credit,
    // resetting the directional trace, or refunding physical recovery.
    ResetOpponentTrafficMemory();
    OpponentEpoch.Reset();
    RoadEdgeReentry.Reset();
    RearCourtesy.Reset();
    ObstructionHistory.Reset();
    JunctionConflictPace.Reset();
    LandingHandback.Reset();
    GridLaunchExposure.Reset();
    RecoveryCorridorHandoff.Reset();
    OncomingYield.Reset();
    ObservedSectorPace.Reset();
    LeaderBrakeWave.Reset();
    PitBerthPassReservation.Reset();
#if !UE_BUILD_SHIPPING
    StrategyDecisionAudit.Reset();
#endif
    VerifiedTurnHandoff.Reset();
    GateReapproach.Reset();
    RoutePacePreview.Reset();
    GripPace.Reset();
    SurfaceDamagePace.Reset();
    SpinThrottleGuard.Reset();
    RejoinPace.Suspend();
    ClearAutonomousAxisSmoothing();
}

void ALatebrakeRivalCar::ResetPilot()
{
    LastQualifiedSessionRevision = 0;
    bHasQualifiedSessionRevision = false;
    HandlingBridge.Reset();
    HandlingObservationSequence = 0;
    Route.Reset();
    FinishClearance.Reset();
    VerifiedTurnHandoff.Reset();
    RoadEdgeReentry.Reset();
    RearCourtesy.Reset();
    ObstructionHistory.Reset();
    JunctionConflictPace.Reset();
    LandingHandback.Reset();
    GridLaunchExposure.Reset();
    RecoveryCorridorHandoff.Reset();
    OncomingYield.Reset();
    ObservedSectorPace.Reset();
    LeaderBrakeWave.Reset();
    PitBerthPassReservation.Reset();
#if !UE_BUILD_SHIPPING
    StrategyDecisionAudit.Reset();
#endif
    RejoinPace.Reset();
    RivalGateTrace.Reset();
    GateReapproach.Reset();
    BendLineStrategy.Reset();
    PassReturn.Reset();
    RoutePacePreview.Reset();
    LocalHeadway.Reset();
    PassIntent.Reset();
    PitMergeCourtesy.Reset();
    HeadwayObservationSequence = 0;
    OpponentEpoch.Reset();
    OpponentEpochSequence = 0;
    FollowingBrakeHold.Reset();
    GripPace.Reset();
    SurfaceDamagePace.Reset();
    SpinThrottleGuard.Reset();
        StraightPassAssist.Reset();
    SetAutonomousControls(0.f, 0.f, false);
}

void ALatebrakeRivalCar::ConfigurePilot(int32 CheckpointCount, int32 RequiredLaps)
{
    // Do not preserve approximation/recovery history from a different
    // event or replay. The RaceProgress clock remains player-authoritative.
    LastQualifiedSessionRevision = 0;
    bHasQualifiedSessionRevision = false;
    HandlingBridge.Reset();
    HandlingObservationSequence = 0;
    Route.Configure(CheckpointCount, RequiredLaps);
    FinishClearance.Reset();
    VerifiedTurnHandoff.Reset();
    RoadEdgeReentry.Reset();
    RearCourtesy.Reset();
    ObstructionHistory.Reset();
    JunctionConflictPace.Reset();
    LandingHandback.Reset();
    GridLaunchExposure.Reset();
    RecoveryCorridorHandoff.Reset();
    OncomingYield.Reset();
    ObservedSectorPace.Reset();
    LeaderBrakeWave.Reset();
    PitBerthPassReservation.Reset();
#if !UE_BUILD_SHIPPING
    StrategyDecisionAudit.Reset();
#endif
    RejoinPace.Reset();
    RivalGateTrace.Reset();
    GateReapproach.Reset();
    BendLineStrategy.Reset();
    PassReturn.Reset();
    RoutePacePreview.Reset();
    LocalHeadway.Reset();
    PassIntent.Reset();
    PitMergeCourtesy.Reset();
    HeadwayObservationSequence = 0;
    OpponentEpoch.Reset();
    OpponentEpochSequence = 0;
    FollowingBrakeHold.Reset();
    GripPace.Reset();
    SurfaceDamagePace.Reset();
    SpinThrottleGuard.Reset();
        StraightPassAssist.Reset();
    SetAutonomousControls(0.f, 0.f, false);
}

void ALatebrakeRivalCar::ApplyFinishClearance(float DeltaSeconds, bool bRaceStillOpen)
{
    if (!FinishClearance.Active() || !bRaceStillOpen)
    {
        FinishClearance.Reset();
        SetAutonomousControls(0.f, 0.f, true);
        return;
    }
    const auto* Player = Cast<ALatebrakeCarPawn>(UGameplayStatics::GetPlayerPawn(this, 0));
    const bool bMeasuredPlayer = IsValid(Player) && Player->IsRacePhysicsReady();
    // The finished-route tick never reaches the normal handling bridge.
    // Honor an explicit choice from the same qualified local driver here
    // too: a completed route may brake, but cannot start a new rollout.
    if (bMeasuredPlayer && Player != this && Player->IsLocallyControlled() &&
        Player->GetHandlingMode() == ELatebrakeHandlingMode::Arcade &&
        GetHandlingMode() == ELatebrakeHandlingMode::SimulationInspired)
    {
        ApplyDriverHandlingTransition(latebrake::RivalHandlingTransition::ReturnToArcade);
        FinishClearance.Reset();
        SetAutonomousControls(0.f, 0.f, true);
        return;
    }
    const FVector Position = GetActorLocation();
    const FVector Velocity = GetVelocity();
    const FVector OtherPosition = bMeasuredPlayer
        ? Player->GetActorLocation() : FVector::ZeroVector;
    const FVector OtherVelocity = bMeasuredPlayer
        ? Player->GetVelocity() : FVector::ZeroVector;
    const auto Ground = GetGroundContactReadout();
    const bool bMeasuredPaved =
        Ground.Live && Ground.QualifiedProbes >= 2 && IsRacePhysicsReady() &&
        GetSurfaceTraction().HasValidSample() && !GetSurfaceTraction().IsOffPavement() &&
        GetTireCondition().HasValidSample() && GetCollisionDamage().HasEligibleFrame() &&
        GetBrakeHeat().HasValidSample();
    // Reuse exactly the measured service-brake forecast used in driving.
    // The resulting optional clearance still cannot exert a motor or steer.
    const auto Brake = latebrake::ApplyRivalCornerBrakeEnvelope(
        {0.0, 0.0, false, false}, {
            FinishClearance.FinishGate(), {Position.X, Position.Y},
            FVector(Velocity.X, Velocity.Y, 0.f).Size(), 1.0,
            GetTireCondition().GripMultiplier(), GetCollisionDamage().LateralGripMultiplier(),
            GetBrakeHeat().ServiceBrakeMultiplier(), false, bMeasuredPaved
        });
    const auto Rollout = FinishClearance.Observe({
        {{Position.X, Position.Y}, static_cast<double>(GetActorRotation().Yaw)},
        {{OtherPosition.X, OtherPosition.Y}, bMeasuredPlayer
            ? static_cast<double>(Player->GetActorRotation().Yaw) : 0.0},
        {Velocity.X, Velocity.Y}, {OtherVelocity.X, OtherVelocity.Y},
        static_cast<double>(DeltaSeconds), Brake.SafeDecelerationCmPerSecondSquared,
        GetTeleportRevision(),
        bMeasuredPlayer ? static_cast<uint64>(Player->GetUniqueID()) + 1 : 0,
        bMeasuredPlayer ? Player->GetTeleportRevision() : 0,
        GetHandlingMode() == ELatebrakeHandlingMode::SimulationInspired,
        bRaceStillOpen, Route.IsFinished(), bMeasuredPaved && Brake.Valid,
        bMeasuredPlayer
    });
    // Raw zero alone would still ramp down prior positive motor/yaw input.
    if (!Rollout.Brake)
    {
        ClearAutonomousAxisSmoothing();
    }
    SetAutonomousControls(0.f, 0.f, Rollout.Brake);
}

void ALatebrakeRivalCar::Tick(float DeltaSeconds)
{
    ALatebrakeRaceGameMode* Mode =
        GetWorld() ? GetWorld()->GetAuthGameMode<ALatebrakeRaceGameMode>() : nullptr;
    // A malformed rival Chaos body must neither accrue approximate route
    // progress nor receive another physics control update. The base pawn
    // independently neutralizes the chassis before it can apply forces.
    if (!Mode || !Mode->IsRaceStartGreen() ||
        !IsRacePhysicsReady() || !latebrake::CanDriveRival(
            Mode->GetRace(), Mode->GetSelectedEvent(),
            Mode->IsCircuitReadyForGameplay(),
            UGameplayStatics::IsGamePaused(this) || Mode->IsMenuOpen() ||
                Mode->IsFocusLossGuardActive() || Mode->IsManualRacePauseActive(),
            Mode->HasLocalPlayerDriver(), Route.IsFinished() && !FinishClearance.Active()))
    {
        // A paused or unready chassis may skip rival ticks entirely.
        // Never carry nearly-eight seconds of pre-pause stall into
        // an immediate post-resume recovery or teleport request.
        Route.SuspendObservation();
        HandlingBridge.Reset();
        FinishClearance.Reset();
        VerifiedTurnHandoff.Reset();
        RoadEdgeReentry.Reset();
        RearCourtesy.Reset();
        ObstructionHistory.Reset();
        JunctionConflictPace.Reset();
        LandingHandback.Reset();
        GridLaunchExposure.Reset();
        RecoveryCorridorHandoff.Reset();
        OncomingYield.Reset();
        ObservedSectorPace.Reset();
        LeaderBrakeWave.Reset();
        PitBerthPassReservation.Reset();
#if !UE_BUILD_SHIPPING
        StrategyDecisionAudit.Reset();
#endif
        OpponentEpoch.Reset();
        RejoinPace.Suspend();
        RivalGateTrace.Reset();
        GateReapproach.Reset();
        BendLineStrategy.Reset();
        PassReturn.Reset();
        RoutePacePreview.Reset();
        LocalHeadway.Reset();
        PassIntent.Reset();
        PitMergeCourtesy.Reset();
        FollowingBrakeHold.Reset();
        GripPace.Reset();
        SurfaceDamagePace.Reset();
        SpinThrottleGuard.Reset();
        StraightPassAssist.Reset();
        SetAutonomousControls(0.f, 0.f, true);
        Super::Tick(DeltaSeconds);
        return;
    }

    // A manually ticked/unusually stalled Unreal world may deliver a
    // nonfinite, zero or >0.10-second DeltaSeconds. Reject it BEFORE
    // CheckpointMotionTrace::Sample updates its position baseline,
    // not only after the route controller has refused a gate credit.
    // Stop propulsion and rebase both physical observation windows.
    if (!latebrake::RivalRouteProgress::HasQualifiedFrameTime(
            static_cast<double>(DeltaSeconds)))
    {
        Route.SuspendObservation();
        HandlingBridge.Reset();
        FinishClearance.Reset();
        VerifiedTurnHandoff.Reset();
        RoadEdgeReentry.Reset();
        RearCourtesy.Reset();
        ObstructionHistory.Reset();
        JunctionConflictPace.Reset();
        LandingHandback.Reset();
        GridLaunchExposure.Reset();
        RecoveryCorridorHandoff.Reset();
        OncomingYield.Reset();
        ObservedSectorPace.Reset();
        LeaderBrakeWave.Reset();
        PitBerthPassReservation.Reset();
#if !UE_BUILD_SHIPPING
        StrategyDecisionAudit.Reset();
#endif
        OpponentEpoch.Reset();
        RejoinPace.Suspend();
        RivalGateTrace.Reset();
        GateReapproach.Reset();
        BendLineStrategy.Reset();
        PassReturn.Reset();
        RoutePacePreview.Reset();
        LocalHeadway.Reset();
        PassIntent.Reset();
        PitMergeCourtesy.Reset();
        FollowingBrakeHold.Reset();
        GripPace.Reset();
        SurfaceDamagePace.Reset();
        SpinThrottleGuard.Reset();
        StraightPassAssist.Reset();
        SetAutonomousControls(0.f, 0.f, true);
        Super::Tick(DeltaSeconds);
        return;
    }

    // Unreal may skip all rival ticks during actual OS/world pause. The
    // shared GameMode epoch changes on pause/menu/focus/restart regardless,
    // so the FIRST resumed qualified frame must rebase both a possible
    // checkpoint trace and any 7.9s stationary/moving stall evidence.
    // Keep previously verified route gates and the audited teleport ledger.
    const uint64 CurrentSessionRevision = Mode->GetCheckpointSessionRevision();
    if (!bHasQualifiedSessionRevision ||
        CurrentSessionRevision != LastQualifiedSessionRevision)
    {
        Route.SuspendObservation();
        HandlingBridge.Reset();
        FinishClearance.Reset();
        VerifiedTurnHandoff.Reset();
        RoadEdgeReentry.Reset();
        RearCourtesy.Reset();
        ObstructionHistory.Reset();
        JunctionConflictPace.Reset();
        LandingHandback.Reset();
        GridLaunchExposure.Reset();
        RecoveryCorridorHandoff.Reset();
        OncomingYield.Reset();
        ObservedSectorPace.Reset();
        LeaderBrakeWave.Reset();
        PitBerthPassReservation.Reset();
#if !UE_BUILD_SHIPPING
        StrategyDecisionAudit.Reset();
#endif
        OpponentEpoch.Reset();
        RejoinPace.Suspend();
        RivalGateTrace.Reset();
        GateReapproach.Reset();
        BendLineStrategy.Reset();
        PassReturn.Reset();
        RoutePacePreview.Reset();
        LocalHeadway.Reset();
        PassIntent.Reset();
        PitMergeCourtesy.Reset();
        FollowingBrakeHold.Reset();
        GripPace.Reset();
        SurfaceDamagePace.Reset();
        SpinThrottleGuard.Reset();
        StraightPassAssist.Reset();
        LastQualifiedSessionRevision = CurrentSessionRevision;
        bHasQualifiedSessionRevision = true;
    }

    // The completed route has no later gate or rival strategy tick.
    // Optional neutral clearance is a separate, bounded physical path.
    if (Route.IsFinished())
    {
        ApplyFinishClearance(DeltaSeconds, !Mode->GetRace().IsFinished());
        Super::Tick(DeltaSeconds);
        return;
    }

    const FVector Position = GetActorLocation();
    const FVector Velocity = GetVelocity();
    const double FlatSpeed = FVector(Velocity.X, Velocity.Y, 0.f).Size();
    const double Heading = FMath::DegreesToRadians(static_cast<double>(GetActorRotation().Yaw));
    const int32 Next = Route.GetNextWaypoint();
#if !UE_BUILD_SHIPPING
    // The independent response is observed later, using this actual body
    // and the prior completed pawn physics contact. No force is inferred.
    const latebrake::RivalAuditKey StrategyAuditKey{
        CurrentSessionRevision, GetTeleportRevision()};
    const auto StrategyGround = GetGroundContactReadout();
    StrategyDecisionAudit.ObserveLaterMotion({
        StrategyAuditKey, static_cast<uint64>(GFrameCounter), FlatSpeed,
        StrategyGround.QualifiedProbes, StrategyGround.Live && IsRacePhysicsReady()
    });
#endif
    if (!latebrake::IsCircuitGate(Next))
    {
        // An event configured with more gates than the original four-point
        // circuit must not steer the rival toward the invalid {0,0} fallback.
        Route.SuspendObservation();
        HandlingBridge.Reset();
        FinishClearance.Reset();
        VerifiedTurnHandoff.Reset();
        RoadEdgeReentry.Reset();
        RearCourtesy.Reset();
        ObstructionHistory.Reset();
        JunctionConflictPace.Reset();
        LandingHandback.Reset();
        GridLaunchExposure.Reset();
        RecoveryCorridorHandoff.Reset();
        OncomingYield.Reset();
        ObservedSectorPace.Reset();
        LeaderBrakeWave.Reset();
        PitBerthPassReservation.Reset();
#if !UE_BUILD_SHIPPING
        StrategyDecisionAudit.Reset();
#endif
        OpponentEpoch.Reset();
        RejoinPace.Suspend();
        RivalGateTrace.Reset();
        GateReapproach.Reset();
        BendLineStrategy.Reset();
        PassReturn.Reset();
        RoutePacePreview.Reset();
        LocalHeadway.Reset();
        PassIntent.Reset();
        PitMergeCourtesy.Reset();
        FollowingBrakeHold.Reset();
        GripPace.Reset();
        SurfaceDamagePace.Reset();
        SpinThrottleGuard.Reset();
        StraightPassAssist.Reset();
        SetAutonomousControls(0.f, 0.f, true);
        Super::Tick(DeltaSeconds);
        return;
    }
    const latebrake::CircuitPoint Waypoint = latebrake::CircuitGate(Next);
    const FVector Target(Waypoint.X, Waypoint.Y, 0.0);
    const double Distance = FVector::Dist2D(Position, Target);

    // Apply the same 3D directional crossing geometry as real player
    // checkpoint actors. A car merely near a gate, reversed through it,
    // outside the lane, or teleported across it cannot earn rival laps.
    // The trace is reset on every race interruption and engine recovery.
    const bool bVerifiedGateCrossed = RivalGateTrace.Sample(
        Next, 0, {{Position.X, Position.Y}, Position.Z},
        Velocity.X, Velocity.Y);
    const ALatebrakeCarPawn* Player = Cast<ALatebrakeCarPawn>(
        UGameplayStatics::GetPlayerPawn(this, 0));
    const bool bPlayerReady = IsValid(Player) && Player->IsRacePhysicsReady();
    const bool bQualifiedLocalDriver = bPlayerReady && Player != this &&
        Player->IsLocallyControlled();
    const uint64 ObservedPlayerActor =
        bPlayerReady ? static_cast<uint64>(Player->GetUniqueID()) + 1 : 0;
    const uint64 ObservedPlayerPlacement =
        bPlayerReady ? Player->GetTeleportRevision() : 0;
    const auto HandlingTransition = HandlingBridge.Observe({
        bQualifiedLocalDriver ? ObservedPlayerActor : 0,
        bQualifiedLocalDriver ? ObservedPlayerPlacement : 0,
        ++HandlingObservationSequence, static_cast<double>(DeltaSeconds),
        bQualifiedLocalDriver,
        bQualifiedLocalDriver &&
            Player->GetHandlingMode() == ELatebrakeHandlingMode::SimulationInspired,
        GetHandlingMode() == ELatebrakeHandlingMode::SimulationInspired
    });
    const bool bNewHandlingMode =
        HandlingTransition != latebrake::RivalHandlingTransition::KeepCurrent;
    if (bNewHandlingMode)
    {
        ApplyDriverHandlingTransition(HandlingTransition);
    }
    // Player placement invalidates measured opponent history even when
    // GameMode's race session revision is unchanged. Keep the qualified
    // rival gate sample above and still apply fresh per-tick traffic brakes.
    const bool bSimulationTraffic =
        GetHandlingMode() == ELatebrakeHandlingMode::SimulationInspired;
    const auto TrafficEpoch = OpponentEpoch.Observe({
        ObservedPlayerActor, ObservedPlayerPlacement,
        ++OpponentEpochSequence, static_cast<double>(DeltaSeconds),
        bSimulationTraffic, bPlayerReady
    });
    if (TrafficEpoch.ResetTrafficMemory)
    {
        ResetOpponentTrafficMemory();
    }
    // The hold at this point reflects the already-applied command for the
    // observation interval just ended, not the next interval's decision.
    // An unavailable player also makes an automatic rejoin unqualified.
    const bool bPreviousObstruction = bSimulationTraffic && bPlayerReady &&
        TrafficEpoch.AllowOptionalTraffic && ObstructionHistory.ExcludesStallOrNewPass(
            Next, ObservedPlayerActor, ObservedPlayerPlacement, HeadwayObservationSequence);
    const bool bStallEvidenceBlockedByTraffic =
        bNewHandlingMode || !bPlayerReady || FollowingBrakeHold.GetRemainingSeconds() > 0.0 ||
        RearCourtesy.OwnsLane() || bPreviousObstruction ||
        !TrafficEpoch.AllowOptionalTraffic;
    const bool bSimulationRecovery =
        GetHandlingMode() == ELatebrakeHandlingMode::SimulationInspired;
    latebrake::SingleRivalRecoverySelection RecoveryLanding{};
    if (bSimulationRecovery && bPlayerReady && !bStallEvidenceBlockedByTraffic &&
        !bVerifiedGateCrossed &&
        Route.MayRequestRecoveryOnNextFrame(static_cast<double>(DeltaSeconds)))
    {
        const ALatebrakeCarPawn* Human = Player;
        const FVector HumanPosition = Human->GetActorLocation();
        const FVector HumanVelocity = Human->GetVelocity();
        const double HumanYaw = static_cast<double>(Human->GetActorRotation().Yaw);
        RecoveryLanding = latebrake::SelectSingleRivalRecovery(Next, {
            true, latebrake::HumanGridSlot,
            static_cast<uint64>(Human->GetUniqueID()) + 1,
            {{HumanPosition.X, HumanPosition.Y}, HumanYaw},
            HumanVelocity.X, HumanVelocity.Y
        });
    }
    // Gate credit still precedes all recovery work. This local permission
    // only prevents creating a recovery attempt when no landing was proved
    // clear in this tick. Arcade retains its original fixed pose behavior.
    const bool bPermitRecoveryRequest = !bSimulationRecovery || RecoveryLanding.Safe();
    // The distance/speed still drive the existing stationary and
    // moving-without-approach recovery policies when no gate was crossed.
    const latebrake::RouteObservation Observation = Route.ObserveVerifiedGate(
        Distance, FlatSpeed, static_cast<double>(DeltaSeconds),
        bVerifiedGateCrossed, bStallEvidenceBlockedByTraffic,
        bPermitRecoveryRequest);
    if (Observation.Advanced)
    {
        // Never bridge a frame sample across two different gate planes.
        RivalGateTrace.Reset();
        GateReapproach.Reset();
        BendLineStrategy.Reset();
        PassReturn.Reset();
        RoutePacePreview.Reset();
        LocalHeadway.Reset();
        PassIntent.Reset();
        PitMergeCourtesy.Reset();
        // Only the physical directional gate trace can trigger this call.
        Mode->ObserveRivalVerifiedGate();
#if !UE_BUILD_SHIPPING
        const auto Receipt = StrategyDecisionAudit.CloseVerifiedGate(
            Next, Route.GetNextWaypoint(), static_cast<uint64>(GFrameCounter), StrategyAuditKey);
        if (Receipt.Valid)
        {
            UE_LOG(LogLatebrakeRivalStrategy, Display,
                TEXT("LATEBRAKE_RIVAL_STRATEGY v=1 gate=%d from_verified=%d commands=%u invalid=%u ")
                TEXT("throttle_request_owner=%s brake_request_owner=%s steer_request_owner=%s ")
                TEXT("withheld=%s requested_filter_cap_frames=%u later_motion=%u later_grounded=%u ")
                TEXT("unavailable_motion=%u mean_observed_speed_cm_s=%u"),
                Receipt.DestinationGate, Receipt.StartsAtVerifiedGate ? 1 : 0,
                Receipt.AcceptedCommands, Receipt.InvalidCommands,
                UTF8_TO_TCHAR(latebrake::RivalAuditStageName(Receipt.ThrottleSource)),
                UTF8_TO_TCHAR(latebrake::RivalAuditStageName(Receipt.BrakeSource)),
                UTF8_TO_TCHAR(latebrake::RivalAuditStageName(Receipt.SteerSource)),
                UTF8_TO_TCHAR(latebrake::RivalAuditWithheldName(Receipt.LeadingWithheld)),
                Receipt.FilterCapFrames, Receipt.MatchedResponses, Receipt.GroundedResponses,
                Receipt.UnavailableResponses, Receipt.MeanObservedSpeedCmS);
        }
#endif
        ObservedSectorPace.OnVerifiedBoundary({
            Next, Route.GetNextWaypoint(), static_cast<uint64>(GFrameCounter),
            Mode->GetRace().GetElapsedSeconds(), {CurrentSessionRevision, GetTeleportRevision()},
            bSimulationTraffic
        });
        VerifiedTurnHandoff.OnVerifiedGate(Next, Route.GetNextWaypoint());
    }

    if (Observation.NeedsRecovery)
    {
        VerifiedTurnHandoff.Reset();
        RoadEdgeReentry.Reset();
        RearCourtesy.Reset();
        ObstructionHistory.Reset();
        JunctionConflictPace.Reset();
        LandingHandback.Reset();
        GridLaunchExposure.Reset();
        RecoveryCorridorHandoff.Reset();
        OncomingYield.Reset();
        ObservedSectorPace.Reset();
        LeaderBrakeWave.Reset();
        PitBerthPassReservation.Reset();
#if !UE_BUILD_SHIPPING
        StrategyDecisionAudit.Reset();
#endif
        RivalGateTrace.Reset();
        GateReapproach.Reset();
        BendLineStrategy.Reset();
        PassReturn.Reset();
        RoutePacePreview.Reset();
        LocalHeadway.Reset();
        PassIntent.Reset();
        PitMergeCourtesy.Reset();
        FollowingBrakeHold.Reset();
        GripPace.Reset();
        SurfaceDamagePace.Reset();
        SpinThrottleGuard.Reset();
        StraightPassAssist.Reset();
        const int32 RecoveryIndex = Route.GetNextWaypoint();
        const latebrake::CircuitPose Pose = bSimulationRecovery
            ? RecoveryLanding.Pose : latebrake::RivalRecovery(RecoveryIndex);
        // Record a recovery outcome only after the same verified engine
        // placement policy used by the local player's paid RECOVER runs.
        // A rejected/misplaced/unstable teleport is a failed ATTEMPT, not a
        // successful recovery. The finite attempt budget is never refunded.
        const bool bRecovered = TryRecoverTo(
            FVector(Pose.Position.X, Pose.Position.Y, 180.0),
            FRotator(0.0, Pose.HeadingDegrees, 0.0));
        const bool bReported = Route.ReportRecoveryResult(bRecovered);
        RejoinPace.OnRecoveryResult(bReported && bRecovered &&
            GetHandlingMode() == ELatebrakeHandlingMode::SimulationInspired);
        RecoveryCorridorHandoff.OnVerifiedLateralPlacement(RecoveryIndex, RecoveryLanding,
            bSimulationRecovery && bReported && bRecovered, static_cast<uint64>(GFrameCounter),
            GetTeleportRevision(), ObservedPlayerActor, ObservedPlayerPlacement);
        if (!bReported || !bRecovered)
        {
            UE_LOG(LogTemp, Warning,
                TEXT("Latebrake: rival recovery placement not verified; retry after new stall"));
        }
        // A failed placement must not reuse the old acceleration command.
        // Keep the waypoint/lap history even when a recovery fails.
        SetAutonomousControls(0.f, 0.f, !bRecovered);
        Super::Tick(DeltaSeconds);
        return;
    }

    if (Observation.Completed)
    {
        VerifiedTurnHandoff.Reset();
        RoadEdgeReentry.Reset();
        RearCourtesy.Reset();
        ObstructionHistory.Reset();
        JunctionConflictPace.Reset();
        LandingHandback.Reset();
        GridLaunchExposure.Reset();
        RecoveryCorridorHandoff.Reset();
        OncomingYield.Reset();
        ObservedSectorPace.Reset();
        LeaderBrakeWave.Reset();
        PitBerthPassReservation.Reset();
#if !UE_BUILD_SHIPPING
        StrategyDecisionAudit.Reset();
#endif
        RejoinPace.Reset();
        RivalGateTrace.Reset();
        GateReapproach.Reset();
        BendLineStrategy.Reset();
        PassReturn.Reset();
        RoutePacePreview.Reset();
        LocalHeadway.Reset();
        PassIntent.Reset();
        PitMergeCourtesy.Reset();
        FollowingBrakeHold.Reset();
        GripPace.Reset();
        SurfaceDamagePace.Reset();
        SpinThrottleGuard.Reset();
        StraightPassAssist.Reset();
        if (!bNewHandlingMode &&
            GetHandlingMode() == ELatebrakeHandlingMode::SimulationInspired)
        {
            FinishClearance.BeginAtVerifiedFinish(Next);
            ApplyFinishClearance(DeltaSeconds, !Mode->GetRace().IsFinished());
        }
        else
        {
            SetAutonomousControls(0.f, 0.f, true);
        }
        Super::Tick(DeltaSeconds);
        return;
    }

    // The same physical sample could still award a verified crossing above.
    // Do not feed the first tick after a mode transition into pace/traffic or
    // apply the previous mode's control filters. The next tick can plan anew.
    if (bNewHandlingMode)
    {
        SetAutonomousControls(0.f, 0.f, true);
        Super::Tick(DeltaSeconds);
        return;
    }

    // The route only advances after a verified forward gate-plane crossing,
    // not when we approach its 440cm radius. Aim 550cm THROUGH that plane
    // and disable the generic proximity-arrival stop. Otherwise the rival
    // can halt before crossing and never complete the real gated lap.
    const latebrake::CircuitPoint NextTarget =
        latebrake::RivalGateRunThroughPoint(Route.GetNextWaypoint());
    const latebrake::RivalGateAim Reapproach = GateReapproach.Update(
        Route.GetNextWaypoint(), {Position.X, Position.Y},
        static_cast<double>(DeltaSeconds),
        GetHandlingMode() == ELatebrakeHandlingMode::SimulationInspired);
    const FVector PlayerPosition = bPlayerReady
        ? Player->GetActorLocation() : FVector::ZeroVector;
    const FVector PlayerVelocity = bPlayerReady
        ? Player->GetVelocity() : FVector::ZeroVector;
    // Returned aims affect steering only. Road and traffic authority still
    // run below. Missed-gate reapproach suspends line choice entirely.
    const bool bAllowOpponentTactics =
        !Reapproach.Reapproaching && TrafficEpoch.AllowOptionalTraffic;
    const auto TurnContact = GetGroundContactReadout();
    const latebrake::RivalTurnHandoffDecision TurnHandoff = VerifiedTurnHandoff.Observe({
        Route.GetNextWaypoint(),
        {{Position.X, Position.Y}, FMath::RadiansToDegrees(Heading)},
        {{PlayerPosition.X, PlayerPosition.Y}, bPlayerReady
            ? static_cast<double>(Player->GetActorRotation().Yaw) : 0.0},
        {Velocity.X, Velocity.Y}, {PlayerVelocity.X, PlayerVelocity.Y},
        static_cast<double>(DeltaSeconds), TurnContact.QualifiedProbes,
        GetHandlingMode() == ELatebrakeHandlingMode::SimulationInspired,
        TurnContact.Live && GetSurfaceTraction().HasValidSample() &&
            !GetSurfaceTraction().IsOffPavement(),
        bAllowOpponentTactics && bPlayerReady
    });
    if (!bAllowOpponentTactics)
    {
        BendLineStrategy.Reset();
        PassReturn.Reset();
        RoutePacePreview.Reset();
        LocalHeadway.Reset();
        PassIntent.Reset();
        PitMergeCourtesy.Reset();
    }
    const latebrake::BendLineAim StrategyAim = !bAllowOpponentTactics ||
        TurnHandoff.OwnsTransition()
        ? latebrake::BendLineAim{}
        : BendLineStrategy.Update({
            Route.GetNextWaypoint(),
            {{Position.X, Position.Y}, FMath::RadiansToDegrees(Heading)},
            {PlayerPosition.X, PlayerPosition.Y},
            {Velocity.X, Velocity.Y}, {PlayerVelocity.X, PlayerVelocity.Y},
            static_cast<double>(DeltaSeconds),
            GetHandlingMode() == ELatebrakeHandlingMode::SimulationInspired,
            IsRacePhysicsReady(), bPlayerReady});
    const latebrake::CircuitPoint PlannedTarget =
        Reapproach.Reapproaching ? Reapproach.Target : NextTarget;
    auto RouteCommand = latebrake::PlanRivalTurn(
        Position.X, Position.Y, Heading, FlatSpeed,
        PlannedTarget.X, PlannedTarget.Y, 440.0, false);
    // A shorter aiming lookahead must never masquerade as a shorter route
    // for the existing longitudinal planner's own braking-distance terms.
    if (StrategyAim.GivesGuidance() && !RouteCommand.Brake && !RouteCommand.Arrived)
    {
        const auto LineSteering = latebrake::PlanRivalTurn(
            Position.X, Position.Y, Heading, FlatSpeed,
            StrategyAim.Target.X, StrategyAim.Target.Y, 440.0, false);
        RouteCommand.Steering = LineSteering.Steering;
    }
    else if (TurnHandoff.UsesAim() && !RouteCommand.Brake && !RouteCommand.Arrived)
    {
        const auto ExitSteering = latebrake::PlanRivalTurn(
            Position.X, Position.Y, Heading, FlatSpeed,
            TurnHandoff.Aim.X, TurnHandoff.Aim.Y, 440.0, false);
        RouteCommand.Steering = ExitSteering.Steering;
    }
    latebrake::PilotCommand Command = latebrake::AnticipateRivalCorner(
        RouteCommand, Route.GetNextWaypoint(), {Position.X, Position.Y}, FlatSpeed);

    // The original anticipator uses a fixed approach window; the newly
    // bounded physical brake forces need an earlier, distance-based forecast.
    // Measure the previous QUALIFIED pawn tick's actual brake heat, tire
    // condition and contact-surface state. Do not predict imaginary grip
    // after focus loss, a recovery teleport or malformed Chaos physics.
    const bool bCornerPhysicsQualified =
        GetSurfaceTraction().HasValidSample() &&
        GetTireCondition().HasValidSample() &&
        GetCollisionDamage().HasEligibleFrame() &&
        GetBrakeHeat().HasValidSample();
    const latebrake::RivalCornerBrakeResult BrakeForecast =
        latebrake::ApplyRivalCornerBrakeEnvelope(Command, {
            Route.GetNextWaypoint(),
            {Position.X, Position.Y}, FlatSpeed,
            GetSurfaceTraction().IsOffPavement()
                ? latebrake::ArcadeSurfaceTraction::OffPavementGripMultiplier
                : 1.0,
            GetTireCondition().GripMultiplier(),
            GetCollisionDamage().LateralGripMultiplier(),
            GetBrakeHeat().ServiceBrakeMultiplier(),
            GetHandlingMode() == ELatebrakeHandlingMode::Arcade,
            bCornerPhysicsQualified});
    Command = BrakeForecast.Command;

    // Apply selected Quick Race difficulty only to this already-valid
    // planner command. Existing grip/traffic/heat/spin safety limits run
    // afterward and can always reduce the requested motor demand.
    Command = latebrake::ApplyRivalDifficulty(
        Command, Mode->GetActiveRivalDifficulty(), FlatSpeed,
        IsRacePhysicsReady());

    if (TurnHandoff.OwnsTransition() && !Command.Brake && !Command.Arrived)
    {
        Command.Throttle = std::min(Command.Throttle, TurnHandoff.ThrottleCeiling);
    }

    // The fixed starter-route preview can only further reduce propulsion
    // after Expert difficulty has applied, and only uses real conditioned
    // brake/grip observations already qualified by the corner forecast.
    if (!Reapproach.Reapproaching)
    {
        const auto PaceStraight =
            latebrake::DescribeFleetIncomingStraight(Route.GetNextWaypoint());
        const double ForwardSpeed = Velocity.X * PaceStraight.Forward.X +
            Velocity.Y * PaceStraight.Forward.Y;
        const double LateralGrip = std::min(1.0,
            (GetSurfaceTraction().IsOffPavement()
                ? latebrake::ArcadeSurfaceTraction::OffPavementGripMultiplier
                : 1.0) *
            GetTireCondition().GripMultiplier() *
            GetCollisionDamage().LateralGripMultiplier());
        Command = RoutePacePreview.Apply(Command, {
            Route.GetNextWaypoint(),
            {{Position.X, Position.Y}, FMath::RadiansToDegrees(Heading)},
            ForwardSpeed, FlatSpeed, static_cast<double>(DeltaSeconds),
            BrakeForecast.SafeDecelerationCmPerSecondSquared, LateralGrip,
            GetHandlingMode() == ELatebrakeHandlingMode::SimulationInspired,
            BrakeForecast.Valid && bCornerPhysicsQualified && IsRacePhysicsReady()
        }).Command;
    }

    // Rival pace adapts to previous-tick real chassis slip, last valid
    // grip condition and current steering demand. It may only throttle
    // down or request braking; it cannot invent route or traffic state.
    Command = GripPace.Apply(Command, {
        static_cast<double>(DeltaSeconds), FlatSpeed,
        static_cast<double>(FVector::DotProduct(
            Velocity, GetActorRightVector())),
        GetTireCondition().GripMultiplier(),
        GetTireCondition().HasValidSample()
    });

    // The prior qualified chassis tick already measured actual paved
    // surface hysteresis and accepted collision damage. Use those real,
    // bounded grip effects to back off corner pace for the physical rival
    // without changing its route, player traffic or authoritative scores.
    // There is deliberately no invented terrain or damage prediction.
    const bool bOffPavement = GetSurfaceTraction().IsOffPavement();
    Command = SurfaceDamagePace.Apply(Command, {
        static_cast<double>(DeltaSeconds), FlatSpeed,
        static_cast<double>(FVector::DotProduct(
            Velocity, GetActorRightVector())),
        bOffPavement
            ? latebrake::ArcadeSurfaceTraction::OffPavementGripMultiplier
            : 1.0,
        GetCollisionDamage().LateralGripMultiplier(),
        bOffPavement,
        GetSurfaceTraction().HasValidSample(),
        GetCollisionDamage().HasEligibleFrame()
    });

    // The previous qualified physical engine-heat sample can modestly
    // reduce rival throttle at road speed, letting the real shared motor
    // policy cool. Low-speed launch and prior braking stay unchanged.
    Command = latebrake::ModerateRivalEngineHeatPace(Command, {
        static_cast<double>(DeltaSeconds), FlatSpeed,
        GetEngineHeat().HeatFraction(),
        GetEngineHeat().HasValidSample(),
        IsRacePhysicsReady()});

    // Plan the control for this physics tick, not one frame after applying
    // the previous command. A fully qualified, same-straight slow player
    // permits a limited passing lane steering target; otherwise preserve
    // the real route's steering and use the existing emergency following
    // and corner-brake systems. No passing command can award a checkpoint.
    // A genuine physical single-rival passing decision uses the actual
    // licensed-engine positions/speeds, not a scripted opponent phantom.
    // Passing only changes bounded STEERING on a paved, away-from-corners
    // straight. The independent traffic-brake guard still runs afterward.
    if (Reapproach.Reapproaching)
    {
        Command = latebrake::RivalGateReapproach::LimitReturnPace(
            Command, FlatSpeed);
        StraightPassAssist.AbortUntilGateChange();
        PassReturn.Cancel();
    }
    const latebrake::RivalPassSample PassSample{
            static_cast<double>(DeltaSeconds),
            Route.GetNextWaypoint(),
            {Position.X, Position.Y},
            {PlayerPosition.X, PlayerPosition.Y},
            Heading, Velocity.X, Velocity.Y,
            PlayerVelocity.X, PlayerVelocity.Y,
            bPlayerReady && IsRacePhysicsReady() &&
                GetSurfaceTraction().HasValidSample() &&
                GetTireCondition().HasValidSample() &&
                GetCollisionDamage().HasEligibleFrame(),
            GetSurfaceTraction().HasValidSample() &&
                !GetSurfaceTraction().IsOffPavement()};
    // The two optional traffic strategies consume the same pose/velocity
    // evidence and local actor epoch. Neither reads a hidden player input.
    const uint64 LeaderActor = bPlayerReady
        ? static_cast<uint64>(Player->GetUniqueID()) + 1 : 0;
    const double LeaderYaw = bPlayerReady
        ? static_cast<double>(Player->GetActorRotation().Yaw) : 0.0;
    latebrake::RivalLocalHeadwaySample LocalTrafficSnapshot{
        Route.GetNextWaypoint(),
        {{Position.X, Position.Y}, FMath::RadiansToDegrees(Heading)},
        {{PlayerPosition.X, PlayerPosition.Y}, LeaderYaw},
        {Velocity.X, Velocity.Y}, {PlayerVelocity.X, PlayerVelocity.Y},
        static_cast<double>(DeltaSeconds),
        BrakeForecast.SafeDecelerationCmPerSecondSquared,
        LeaderActor, ++HeadwayObservationSequence,
        GetHandlingMode() == ELatebrakeHandlingMode::SimulationInspired,
        bPlayerReady && bCornerPhysicsQualified && BrakeForecast.Valid,
        false
    };
    const bool bCommittedPass = StraightPassAssist.IsActive();
    const latebrake::RivalPassOutput ProposedPass = !bAllowOpponentTactics || RearCourtesy.OwnsLane()
        || OncomingYield.OwnsLane()
        || (!bCommittedPass && !Observation.Advanced &&
            (bPreviousObstruction || RecoveryCorridorHandoff.OwnsPlacement()))
        ? latebrake::RivalPassOutput{Command, false, 0.0}
        : StraightPassAssist.Apply(Command, PassSample);
    // Only the measured player entering/occupying the real bay can reserve
    // it against a passing plan. This does not interpret a pit button, alter
    // the true service logic or replace its existing egress courtesy.
    const auto PlayerRoad = bSimulationTraffic && bPlayerReady
        ? Player->GetGroundContactReadout() : latebrake::ChassisContactReadout{};
    const bool bBerthPair = bAllowOpponentTactics && bPlayerReady && Player->IsLocallyControlled() &&
        PlayerRoad.Live && PlayerRoad.QualifiedProbes >= 2 &&
        Player->GetSurfaceTraction().HasValidSample() &&
        !Player->GetSurfaceTraction().IsOffPavement() &&
        TurnContact.Live && TurnContact.QualifiedProbes >= 2 && PassSample.Paved;
    const auto PitBerth = PitBerthPassReservation.Apply(Command, ProposedPass, {
        LocalTrafficSnapshot, static_cast<uint64>(GFrameCounter), GetTeleportRevision(),
        ObservedPlayerPlacement, bBerthPair
    }, bCommittedPass);
    // The earlier acceleration-aware hazard arbiter still evaluates the
    // original proposal. Its established abort can require a genuine brake.
    const latebrake::RivalPassIntentDecision Intent =
        !bAllowOpponentTactics
            ? latebrake::RivalPassIntentDecision{ProposedPass}
            : PassIntent.Apply(Command, ProposedPass, LocalTrafficSnapshot, bCommittedPass);
    const bool bPassHazardOwns = Intent.Disposition == latebrake::PassIntentDisposition::Veto ||
        Intent.Disposition == latebrake::PassIntentDisposition::Abort ||
        Intent.Output.Command.Brake || Intent.Output.Command.Arrived;
    const bool bPitOwnsPass = !bPassHazardOwns &&
        PitBerth.Directive != latebrake::PitBerthPassDirective::Unmodified;
    if (Intent.Disposition == latebrake::PassIntentDisposition::Veto ||
        Intent.Disposition == latebrake::PassIntentDisposition::Abort ||
        (bPitOwnsPass && (PitBerth.Directive == latebrake::PitBerthPassDirective::DeclineNew ||
                        PitBerth.Directive == latebrake::PitBerthPassDirective::ReturnToCenter)))
    {
        StraightPassAssist.AbortUntilGateChange();
        PassReturn.Cancel();
    }
    const latebrake::RivalPassOutput LegacyPassing = bPitOwnsPass ? PitBerth.Output : Intent.Output;
    const latebrake::RivalPassOutput Passing = !bAllowOpponentTactics || bPitOwnsPass
        ? LegacyPassing
        : PassReturn.Apply(Command, LegacyPassing, {PassSample,
            GetHandlingMode() == ELatebrakeHandlingMode::SimulationInspired}).Output;
    const latebrake::PilotCommand SafePassCommand = Passing.Command;
    LocalTrafficSnapshot.Passing = Passing.Passing;
    const latebrake::PilotCommand FollowingPacedCommand = !bAllowOpponentTactics
        ? SafePassCommand
        : LocalHeadway.Apply(SafePassCommand, LocalTrafficSnapshot).Command;
    // Only measured egress from the authored pit bay can add this throttle
    // ceiling. No pit service command or player/rival route change is issued.
    const latebrake::PilotCommand HeadwayCommand = !bAllowOpponentTactics
        ? FollowingPacedCommand
        : PitMergeCourtesy.Apply(FollowingPacedCommand, LocalTrafficSnapshot).Command;
    // Reuse the previous qualified physical grip/heat braking forecast.
    // The lane policy fails closed if this becomes invalid or unavailable;
    // it must not assume perfect dry-road braking after a damaged chassis.
    const latebrake::PilotCommand TrafficCommand =
        latebrake::YieldRivalToPlayer(HeadwayCommand, {
            Position.X, Position.Y, Heading, FlatSpeed,
            PlayerPosition.X, PlayerPosition.Y,
            PlayerVelocity.X, PlayerVelocity.Y, bPlayerReady,
            Velocity.X, Velocity.Y,
            BrakeForecast.SafeDecelerationCmPerSecondSquared
        });
    // A short, fail-closed hold prevents brake chatter near the
    // projected contact boundary; it cannot re-route or score a rival.
    const latebrake::PilotCommand HeldTrafficCommand =
        FollowingBrakeHold.Apply(
            TrafficCommand, static_cast<double>(DeltaSeconds),
            bPlayerReady, TrafficCommand.Brake && !SafePassCommand.Brake);
    // An emergency following-brake decision may legitimately arrive
    // before the rival has physically completed its passing lane shift.
    // Braking with the passing steer still active can direct the car
    // into the player. Abort, restore original route steering, and keep
    // the real traffic brake and 0.18-second hold authoritative.
    const latebrake::RivalPassTrafficResolution PassResolution =
        latebrake::ResolveRivalPassTraffic(
            Command, Passing, HeldTrafficCommand);
    if (bPitOwnsPass && PitBerth.Directive == latebrake::PitBerthPassDirective::HoldCommitted &&
        !PassResolution.Command.Brake && !PassResolution.Command.Arrived)
    {
        ClearAutonomousAxisSmoothing();
    }
    if (PassResolution.AbortPassing)
    {
        // The original Reset erased the aborted lane's history, allowing
        // a fresh pass toward the same player on the very next Tick.
        // Keep this gate blocked until verified route progression; pause,
        // restart and recovery paths still call the full Reset().
        StraightPassAssist.AbortUntilGateChange();
        PassReturn.Cancel();
    }
    // Only real accepted support probes and a known off-pavement sample
    // qualify a shallow authored-shoulder return. Existing traffic brake
    // and passing authority take priority; yaw and spin remain downstream.
    const auto ReentrySupport = GetGroundContactReadout();
    // This history uses the physical interval that just ended. Only its
    // matching next observation can suppress optional pass/stall evidence;
    // the verified gate and authoritative emergency are already resolved.
    ObstructionHistory.Observe({
        LocalTrafficSnapshot, ObservedPlayerPlacement,
        bAllowOpponentTactics && bPlayerReady && Player->IsLocallyControlled() &&
            ReentrySupport.Live && ReentrySupport.QualifiedProbes >= 2 &&
            PassSample.Paved && !Passing.Passing && !bCommittedPass &&
            !Reapproach.Reapproaching && !TurnHandoff.OwnsTransition() &&
            !RearCourtesy.OwnsLane() && !PassResolution.AbortPassing,
        TrafficCommand.Brake && !HeadwayCommand.Brake
    });
    const auto RoadEdge = RoadEdgeReentry.Apply(
        PassResolution.Command,
        {LocalTrafficSnapshot, ReentrySupport.QualifiedProbes, ReentrySupport.Live,
         GetSurfaceTraction().HasValidSample(), GetSurfaceTraction().IsOffPavement(),
         bAllowOpponentTactics && !PassResolution.AbortPassing}
    );
    // Rear courtesy never initiates a rival pass. Earlier physical brakes
    // and active tactical owners keep priority, including shoulder return.
    // Only measured traffic about a real local player could justify it.
    const bool bCourtesyPriorityBlocked = Reapproach.Reapproaching ||
        TurnHandoff.OwnsTransition() || Passing.Passing || bCommittedPass ||
        PassResolution.AbortPassing ||
        RoadEdge.Status == latebrake::RoadEdgeReentryStatus::Reentering ||
        RoadEdge.Status == latebrake::RoadEdgeReentryStatus::Settling ||
        RoadEdge.Status == latebrake::RoadEdgeReentryStatus::TrafficBlocked ||
        GetSurfaceTraction().IsOffPavement();
    const auto Courtesy = RearCourtesy.Apply(RoadEdge.Command, {
        PassSample, ObservedPlayerActor, ObservedPlayerPlacement, LeaderYaw,
        bSimulationTraffic, ReentrySupport.Live && ReentrySupport.QualifiedProbes >= 2,
        bAllowOpponentTactics && bPlayerReady && Player->IsLocallyControlled(),
        bCourtesyPriorityBlocked
    });
    const latebrake::PilotCommand ObstructionPaced =
        ObstructionHistory.ApplyHandback(Courtesy.Command);
    // Before a real gate, these measured cars may approach the authored
    // corner from different road slabs. The optional projection never
    // asks for a brake, new steering, or a checkpoint result.
    const bool bJunctionPairQualified = bAllowOpponentTactics && bPlayerReady &&
        Player->IsLocallyControlled() &&
        ReentrySupport.Live && ReentrySupport.QualifiedProbes >= 2 &&
        PlayerRoad.Live && PlayerRoad.QualifiedProbes >= 2 &&
        PassSample.Paved && Player->GetSurfaceTraction().HasValidSample() &&
        !Player->GetSurfaceTraction().IsOffPavement();
    const latebrake::PilotCommand JunctionPaced =
        JunctionConflictPace.Apply(ObstructionPaced, {
            LocalTrafficSnapshot, ObservedPlayerPlacement, bJunctionPairQualified,
            bCourtesyPriorityBlocked || RearCourtesy.OwnsLane() ||
                Observation.Advanced
        }).Command;
    // The successful recovery proof above may have required an avoidance
    // offset. Don't steer immediately into the player that forced that
    // offset. The current supported slab and both live motion samples
    // independently qualify any bounded steer before final yaw safeguards.
    const auto RecoveryCorridor = RecoveryCorridorHandoff.Apply(JunctionPaced, {
        LocalTrafficSnapshot, static_cast<uint64>(GFrameCounter), GetTeleportRevision(),
        ObservedPlayerPlacement, ReentrySupport.Live && ReentrySupport.QualifiedProbes >= 2 &&
            PassSample.Paved,
        bAllowOpponentTactics && bPlayerReady && Player->IsLocallyControlled(),
        bCourtesyPriorityBlocked || RearCourtesy.OwnsLane() || Observation.Advanced
    });
    // A real opposing driver on the same long authored straight is
    // different from a rear overtake or perpendicular junction threat.
    // Existing brake/arrival, pass/recovery and actual grid exposure
    // remain authoritative. Only a checked early parallel lane can steer.
    const auto Oncoming = OncomingYield.Apply(RecoveryCorridor.Command, {
        LocalTrafficSnapshot, static_cast<uint64>(GFrameCounter), GetTeleportRevision(),
        ObservedPlayerPlacement, bJunctionPairQualified,
        bCourtesyPriorityBlocked || RearCourtesy.OwnsLane() ||
            RecoveryCorridorHandoff.OwnsPlacement() || Observation.Advanced ||
            Mode->GetRace().GetElapsedSeconds() <= latebrake::RivalGridLaunchExposure::LaunchWindowSeconds
    });
    // Ordinary following's time-to-contact assumes constant velocity.
    // Only real repeated deceleration of the same observed leader can add
    // a soft lift here; the existing emergency and all lateral owners win.
    const auto BrakingWave = LeaderBrakeWave.Apply(Oncoming.Command, {
        LocalTrafficSnapshot, static_cast<uint64>(GFrameCounter), GetTeleportRevision(),
        ObservedPlayerPlacement, bJunctionPairQualified,
        bCourtesyPriorityBlocked || RearCourtesy.OwnsLane() ||
            RecoveryCorridorHandoff.OwnsPlacement() || OncomingYield.OwnsLane() ||
            Observation.Advanced
    });
    const auto FollowingCommand = BrakingWave.Command;
    if (Oncoming.Phase == latebrake::OncomingYieldPhase::Waiting)
    {
        ClearAutonomousAxisSmoothing();
    }
    if (RecoveryCorridor.Phase == latebrake::RecoveryCorridorPhase::WaitingForClearance ||
        RecoveryCorridor.Phase == latebrake::RecoveryCorridorPhase::Reacquiring)
    {
        ClearAutonomousAxisSmoothing();
    }
    if (Courtesy.Phase == latebrake::RivalRearCourtesyPhase::WaitingForClearance &&
        FollowingCommand.Brake && !RoadEdge.Command.Brake && !bCourtesyPriorityBlocked)
    {
        // Do not keep applying residual steering into the adjacent player
        // when the measured merge is no longer clear.
        ClearAutonomousAxisSmoothing();
    }

    // Read real Chaos angular velocity AFTER all route, corner, road,
    // collision and traffic decisions. Reduce same-direction steering
    // only when the chassis is already rotating quickly at speed.
    // This does not change braking, throttle, waypoint or recovery logic.
    const FVector ActualAngularVelocity =
        Chassis->GetPhysicsAngularVelocityInRadians();
    const latebrake::PilotCommand SafeTrafficCommand =
        latebrake::ModerateRivalYawRate(FollowingCommand, {
            static_cast<double>(DeltaSeconds),
            FlatSpeed,
            static_cast<double>(ActualAngularVelocity.Z),
            true
        });
    // Apply a final, bounded propulsion-only spin guard using actual
    // Chaos angular velocity and chassis lateral motion. Never steer,
    // brake, award laps or bypass existing route/traffic authority.
    const latebrake::PilotCommand SpinLimitedCommand =
        SpinThrottleGuard.Apply(SafeTrafficCommand, {
            static_cast<double>(DeltaSeconds), FlatSpeed,
            static_cast<double>(FVector::DotProduct(
                Velocity, GetActorRightVector())),
            static_cast<double>(ActualAngularVelocity.Z), true
        });
    const latebrake::PilotCommand PostRejoinCommand = RejoinPace.Apply(
        SpinLimitedCommand, static_cast<double>(DeltaSeconds),
        GetHandlingMode() == ELatebrakeHandlingMode::SimulationInspired);
    // ReentrySupport is the prior accepted base physics frame's contact.
    // Position/Velocity are current Chaos observations. Constrain both
    // command and positive smoothing before base Tick refreshes the probes,
    // including the tick where the tires first physically regain contact.
    const auto Landing = LandingHandback.Apply(PostRejoinCommand, {
        static_cast<uint64>(GFrameCounter), GetTeleportRevision(),
        static_cast<double>(DeltaSeconds), Position.Z, Velocity.Z,
        ReentrySupport.QualifiedProbes, ReentrySupport.DriveTractionPercent,
        bSimulationTraffic, IsRacePhysicsReady(), ReentrySupport.Live
    });
    // Only the real post-green clock and original two physical grid slots
    // can authorize a launch advisory. No alternate start timer or car.
    const auto GridLaunch = GridLaunchExposure.Apply(Landing.Command, {
        LocalTrafficSnapshot, static_cast<uint64>(GFrameCounter),
        CurrentSessionRevision, GetTeleportRevision(), ObservedPlayerPlacement,
        Mode->GetRace().GetElapsedSeconds(), Mode->GetRaceStartPhase(),
        bJunctionPairQualified,
        Route.GetNextWaypoint() == 0 && Route.GetCompletedLaps() == 0 && !Observation.Advanced,
        bCourtesyPriorityBlocked || RearCourtesy.OwnsLane() ||
            bPreviousObstruction || Landing.PositiveThrottleMemoryCeiling < 1.0
    });
    // Distinguish ordinary route braking (part of clean pace) from traffic,
    // relocation and other tactical compromises. Never calibrate against a
    // compromised or counter-steered pass; this clock is read-only.
    const bool bObservedSectorBusy = !bAllowOpponentTactics || !bPlayerReady || bPitOwnsPass ||
        FollowingBrakeHold.GetRemainingSeconds() > 0.0 || Passing.Passing ||
        bCommittedPass || Reapproach.Reapproaching || PassResolution.AbortPassing ||
        RearCourtesy.OwnsLane() || RecoveryCorridorHandoff.OwnsPlacement() ||
        OncomingYield.OwnsLane() || bPreviousObstruction ||
        RoadEdge.Status == latebrake::RoadEdgeReentryStatus::Reentering ||
        RoadEdge.Status == latebrake::RoadEdgeReentryStatus::Settling ||
        RoadEdge.Status == latebrake::RoadEdgeReentryStatus::TrafficBlocked ||
        TrafficCommand.Throttle + 1.0e-6 < HeadwayCommand.Throttle ||
        HeadwayCommand.Throttle + 1.0e-6 < SafePassCommand.Throttle ||
        (TrafficCommand.Brake && !HeadwayCommand.Brake) ||
        JunctionPaced.Throttle + 1.0e-6 < ObstructionPaced.Throttle ||
        Landing.PositiveThrottleMemoryCeiling < 1.0 ||
        GridLaunch.PositiveThrottleCeiling < 1.0 || BrakingWave.PositiveThrottleCeiling < 1.0;
    const auto SectorPace = ObservedSectorPace.Apply(GridLaunch.Command, {
        Route.GetNextWaypoint(), static_cast<uint64>(GFrameCounter),
        {CurrentSessionRevision, GetTeleportRevision()}, Mode->GetRace().GetElapsedSeconds(),
        static_cast<double>(DeltaSeconds),
        {{Position.X, Position.Y}, FMath::RadiansToDegrees(Heading)}, {Velocity.X, Velocity.Y},
        BrakeForecast.SafeDecelerationCmPerSecondSquared, bSimulationTraffic,
        ReentrySupport.Live && ReentrySupport.QualifiedProbes >= 2 && PassSample.Paved &&
            bCornerPhysicsQualified, bObservedSectorBusy
    });
    CapAutonomousForwardThrottleHistory(
        static_cast<float>(BrakingWave.PositiveThrottleCeiling));
    CapAutonomousForwardThrottleHistory(
        static_cast<float>(SectorPace.PositiveThrottleCeiling));
    CapAutonomousForwardThrottleHistory(
        static_cast<float>(Oncoming.PositiveThrottleCeiling));
    CapAutonomousForwardThrottleHistory(
        static_cast<float>(RecoveryCorridor.PositiveThrottleCeiling));
    CapAutonomousForwardThrottleHistory(
        static_cast<float>(GridLaunch.PositiveThrottleCeiling));
    CapAutonomousForwardThrottleHistory(
        static_cast<float>(Landing.PositiveThrottleMemoryCeiling));
    const auto SafeSpinCommand = SectorPace.Command;
#if !UE_BUILD_SHIPPING
    // Provenance of requests only: all entries are the actual outputs of
    // the ordered cascade above. The receipt never feeds back into them.
    uint32 Withheld = 0;
    using WithheldReason = latebrake::RivalAuditWithheld;
    if (!bSimulationTraffic) Withheld |= latebrake::RivalAuditBit(WithheldReason::Legacy);
    if (!bPlayerReady) Withheld |= latebrake::RivalAuditBit(WithheldReason::PlayerMissing);
    if (!TrafficEpoch.AllowOptionalTraffic)
        Withheld |= latebrake::RivalAuditBit(WithheldReason::PlayerEpochUnavailable);
    if (!ReentrySupport.Live || ReentrySupport.QualifiedProbes < 2 || !PassSample.Paved)
        Withheld |= latebrake::RivalAuditBit(WithheldReason::SurfaceUnqualified);
    if (HeldTrafficCommand.Brake)
        Withheld |= latebrake::RivalAuditBit(WithheldReason::UpstreamBrake);
    if (bPitOwnsPass)
        Withheld |= latebrake::RivalAuditBit(WithheldReason::PitBerthReserved);
    if (Reapproach.Reapproaching || TurnHandoff.OwnsTransition() ||
        RecoveryCorridorHandoff.OwnsPlacement())
        Withheld |= latebrake::RivalAuditBit(WithheldReason::RouteRecoveryPriority);
    if (TurnHandoff.Status == latebrake::TurnHandoffStatus::TrafficBlocked ||
        RearCourtesy.Phase == latebrake::RivalRearCourtesyPhase::WaitingForClearance ||
        RecoveryCorridor.Phase == latebrake::RecoveryCorridorPhase::WaitingForClearance ||
        Oncoming.Phase == latebrake::OncomingYieldPhase::Waiting)
        Withheld |= latebrake::RivalAuditBit(WithheldReason::ProjectedLaneBlocked);
    if (Command.Throttle == SafeSpinCommand.Throttle && Command.Steering == SafeSpinCommand.Steering &&
        Command.Brake == SafeSpinCommand.Brake)
        Withheld |= latebrake::RivalAuditBit(WithheldReason::NoOptionalChange);
    StrategyDecisionAudit.RecordRequest({
        StrategyAuditKey, static_cast<uint64>(GFrameCounter), Route.GetNextWaypoint(),
        {RouteCommand, Command, ProposedPass.Command, PitBerth.Output.Command,
         SafePassCommand, FollowingPacedCommand, HeadwayCommand,
         TrafficCommand, HeldTrafficCommand, PassResolution.Command, RoadEdge.Command,
         Courtesy.Command, ObstructionPaced, JunctionPaced, RecoveryCorridor.Command,
         Oncoming.Command, BrakingWave.Command, SafeTrafficCommand, SpinLimitedCommand, PostRejoinCommand,
         Landing.Command, GridLaunch.Command, SectorPace.Command},
        Withheld, std::min({BrakingWave.PositiveThrottleCeiling, SectorPace.PositiveThrottleCeiling,
                          Oncoming.PositiveThrottleCeiling,
                          RecoveryCorridor.PositiveThrottleCeiling, GridLaunch.PositiveThrottleCeiling,
                          Landing.PositiveThrottleMemoryCeiling})
    });
#endif
    SetAutonomousControls(static_cast<float>(SafeSpinCommand.Throttle),
                          static_cast<float>(SafeSpinCommand.Steering),
                          SafeSpinCommand.Brake);
    Super::Tick(DeltaSeconds);
}
