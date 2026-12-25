#pragma once

#include "CoreMinimal.h"
#include "AI/RivalRouteProgress.h"
#include "AI/RivalHandlingBridge.h"
#include "AI/RivalRejoinPace.h"
#include "AI/RivalGateReapproach.h"
#include "AI/RivalBendLineStrategy.h"
#include "AI/RivalPassReturnStrategy.h"
#include "AI/RivalRoutePacePreview.h"
#include "AI/RivalLocalHeadway.h"
#include "AI/RivalPassIntentArbiter.h"
#include "AI/RivalPitMergeCourtesy.h"
#include "AI/RivalOpponentEpoch.h"
#include "AI/RivalVerifiedTurnHandoff.h"
#include "AI/RivalFinishClearance.h"
#include "AI/RivalRoadEdgeReentry.h"
#include "AI/RivalRearCourtesy.h"
#include "AI/RivalObstructionHistory.h"
#include "AI/RivalJunctionConflictPace.h"
#include "AI/RivalLandingHandback.h"
#include "AI/RivalGridLaunchExposure.h"
#include "AI/RivalRecoveryCorridorHandoff.h"
#include "AI/RivalOncomingYield.h"
#include "AI/RivalObservedSectorPace.h"
#include "AI/RivalLeaderBrakeWave.h"
#include "AI/RivalPitBerthPassReservation.h"
#if !UE_BUILD_SHIPPING
#include "AI/RivalStrategyDecisionAudit.h"
#endif
#include "Racing/CheckpointMotionTrace.h"
#include "AI/RivalFollowingBrakeHold.h"
#include "AI/RivalGripPace.h"
#include "AI/RivalSurfaceDamagePace.h"
#include "AI/RivalSpinThrottleGuard.h"
#include "AI/RivalStraightPassAssist.h"
#include "Vehicles/LatebrakeCarPawn.h"
#include "LatebrakeRivalCar.generated.h"

/**
 * Experimental circuit rival, not yet qualified as competitive race AI.
 * Portable route tracking counts approximate waypoint laps and recovers when
 * physically stuck; authoritative player rewards remain separate.
 */
UCLASS()
class LATEBRAKE_API ALatebrakeRivalCar : public ALatebrakeCarPawn
{
    GENERATED_BODY()

public:
    ALatebrakeRivalCar();
    virtual void Tick(float DeltaSeconds) override;
    void ResetPilot();
    // Event configuration controls route-length telemetry; it never grants
    // authoritative race placement or player checkpoint progression.
    void ConfigurePilot(int32 CheckpointCount, int32 RequiredLaps);
    int32 GetExpectedLaps() const { return Route.GetRequiredLaps(); }
    int32 GetApproximateLaps() const { return Route.GetCompletedLaps(); }
    // The live rival's next forward verified gate; no physical placement
    // or timing authority is inferred from this index.
    int32 GetNextVerifiedGate() const { return Route.GetNextWaypoint(); }
    int32 GetVerifiedGateCount() const { return Route.GetWaypointCount(); }
    int32 GetPilotRecoveries() const { return Route.GetRecoveryCount(); }
    int32 GetPilotSuccessfulRecoveries() const { return Route.GetSuccessfulRecoveryCount(); }
    int32 GetPilotFailedRecoveries() const { return Route.GetFailedRecoveryCount(); }
    bool HasCompletedRoute() const { return Route.IsFinished(); }

private:
    void ResetOpponentTrafficMemory();
    void ApplyDriverHandlingTransition(latebrake::RivalHandlingTransition Transition);
    void ApplyFinishClearance(float DeltaSeconds, bool bRaceStillOpen);
    // Read the GameMode's authoritative pause/menu/restart epoch even
    // when paused Unreal actor ticks never executed the not-ready guard.
    uint64 LastQualifiedSessionRevision = 0;
    bool bHasQualifiedSessionRevision = false;
    latebrake::RivalRouteProgress Route{4, 3};
    latebrake::RivalHandlingBridge HandlingBridge;
    uint64 HandlingObservationSequence = 0;
    latebrake::RivalRejoinPace RejoinPace;
    latebrake::RivalGateReapproach GateReapproach;
    latebrake::RivalBendLineStrategy BendLineStrategy;
    latebrake::RivalPassReturnStrategy PassReturn;
    latebrake::RivalRoutePacePreview RoutePacePreview;
    latebrake::RivalLocalHeadway LocalHeadway;
    latebrake::RivalPassIntentArbiter PassIntent;
    latebrake::RivalPitMergeCourtesy PitMergeCourtesy;
    latebrake::RivalOpponentEpoch OpponentEpoch;
    latebrake::RivalVerifiedTurnHandoff VerifiedTurnHandoff;
    latebrake::RivalFinishClearance FinishClearance;
    latebrake::RivalRoadEdgeReentry RoadEdgeReentry;
    latebrake::RivalRearCourtesy RearCourtesy;
    latebrake::RivalObstructionHistory ObstructionHistory;
    latebrake::RivalJunctionConflictPace JunctionConflictPace;
    latebrake::RivalLandingHandback LandingHandback;
    latebrake::RivalGridLaunchExposure GridLaunchExposure;
    latebrake::RivalRecoveryCorridorHandoff RecoveryCorridorHandoff;
    latebrake::RivalOncomingYield OncomingYield;
    latebrake::RivalObservedSectorPace ObservedSectorPace;
    latebrake::RivalLeaderBrakeWave LeaderBrakeWave;
    latebrake::RivalPitBerthPassReservation PitBerthPassReservation;
#if !UE_BUILD_SHIPPING
    latebrake::RivalStrategyDecisionAudit StrategyDecisionAudit;
#endif
    uint64 OpponentEpochSequence = 0;
    uint64 HeadwayObservationSequence = 0;
    latebrake::CheckpointMotionTrace RivalGateTrace;
    latebrake::RivalFollowingBrakeHold FollowingBrakeHold;
    latebrake::RivalGripPace GripPace;
    latebrake::RivalSurfaceDamagePace SurfaceDamagePace;
    latebrake::RivalSpinThrottleGuard SpinThrottleGuard;
    latebrake::RivalStraightPassAssist StraightPassAssist;
};
