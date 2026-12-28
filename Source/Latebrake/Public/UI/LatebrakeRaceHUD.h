#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Racing/WrongWayIndicator.h"
#include "Racing/StuckRecoveryHint.h"
#include "Track/OffTrackAdvisor.h"
#include "Track/RivalProximityIndicator.h"
#include "Track/RivalRelativeMotion.h"
#include "UI/MenuDetailPager.h"
#include "UI/HudMenuMouseControls.h"
#include "UI/MainMenuDashboard.h"
#include "Telemetry/SimulationGroundCoverage.h"
#include "LatebrakeRaceHUD.generated.h"

class APawn;

UCLASS()
class LATEBRAKE_API ALatebrakeRaceHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void DrawHUD() override;
    void ScrollMenuDetails(int direction);
    bool TryScrollMenuMouse(double x, double y, int direction);
    latebrake::DesktopMenuMouseAction HitTestMenuMouse(double x, double y) const;
    latebrake::MainMenuDashboardHit HitTestMainMenuDashboard(
        double x, double y, const APawn* InputPawn, uint64& OutRevision) const;
    bool TryAdvanceMainMenuFocus(const APawn* InputPawn, int Direction);
    latebrake::MainMenuDashboardHit SelectFocusedMainMenuCard(
        const APawn* InputPawn, uint64& OutRevision) const;

private:
    latebrake::MainMenuDashboardSnapshot ReadMainMenuInputSnapshot(
        const APawn* InputPawn, int32& Width, int32& Height) const;
    // Advisory only: no race awarding, control input or network telemetry.
    latebrake::WrongWayIndicator WrongWayHint;
    latebrake::StuckRecoveryHint StuckHint;
    latebrake::OffTrackIndicator OffTrackHint;
    latebrake::RivalProximityIndicator RivalProximityHint;
    latebrake::RivalRelativeMotionTracker RivalRelativeMotionHint;
    latebrake::MenuDetailPager MenuPager;
    latebrake::DesktopMenuMouseLayout PaintedMenuDock;
    latebrake::DesktopMenuMouseAvailability PaintedMenuDockActions;
    TWeakObjectPtr<APawn> PaintedMenuDockPawn;
    uint64 PaintedMenuDockRevision = 0;
    int32 PaintedMenuDockWidth = 0;
    int32 PaintedMenuDockHeight = 0;
    latebrake::MainMenuDashboardPresentation MainDashboard;
    TWeakObjectPtr<APawn> MainDashboardPawn;
    latebrake::MainMenuDashboardSnapshot MainMenuFrameSnapshot;
    int32 MainMenuFrameWidth = 0;
    int32 MainMenuFrameHeight = 0;
    int MainMenuFocus = 0;
    uint64 MainMenuFocusRevision = 0;
    TWeakObjectPtr<APawn> MainMenuFocusPawn;
    latebrake::SimulationGroundCoverage SimulationGround;
    TWeakObjectPtr<APawn> GroundCoveragePawn;
    uint64 GroundCoverageSession = 0;
    uint64 GroundCoverageTeleport = 0;
    TWeakObjectPtr<APawn> LastWayfindingPawn;
    uint64 LastWayfindingSession = 0;
    uint64 LastWayfindingTeleport = 0;
    int32 LastRivalVerifiedRecoveries = 0;
};
