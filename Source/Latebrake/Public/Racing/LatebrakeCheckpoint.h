#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Racing/CheckpointSessionTrace.h"
#include "Racing/GateDiagnosticWindow.h"
#include "LatebrakeCheckpoint.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UPointLightComponent;

UCLASS()
class LATEBRAKE_API ALatebrakeCheckpoint : public AActor
{
    GENERATED_BODY()

public:
    ALatebrakeCheckpoint();

    virtual void Tick(float DeltaSeconds) override;

    void SetCheckpointIndex(int32 InIndex) { CheckpointIndex = InIndex; }

private:
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<USphereComponent> Trigger;

    UPROPERTY(VisibleAnywhere)
    TObjectPtr<UStaticMeshComponent> Marker;

    // Purely cosmetic non-colliding light, enabled only for the next
    // authoritative checkpoint during an active, ready session.
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<UPointLightComponent> ObjectiveBeacon;

    void RefreshObjectiveMarker();
    bool bObjectiveMarkerInitialized = false;
    bool bObjectiveMarkerVisible = false;
    bool bObjectiveMarkerHighlighted = false;

    int32 CheckpointIndex = INDEX_NONE;

    // Player identity change and per-pawn RecoverTo generations invalidate
    // an old sample before attempting to credit a physical plane crossing.
    TWeakObjectPtr<AActor> LastObservedPlayer;
    latebrake::CheckpointSessionTrace MotionTrace;

    // Plain POD fields (no UHT preprocessor branches inside UCLASS).
    // Only accessed by opt-in diagnostics code in non-shipping builds.
    latebrake::CircuitGateDecision LastLoggedDecision =
        latebrake::CircuitGateDecision::NoForwardPlaneCrossing;
    bool bHadLoggedDecision = false;
    latebrake::GateDiagnosticWindow DiagnosticWindow;
    uint64 LastDiagnosticSessionRevision = 0;
    bool bHasDiagnosticSession = false;
};
