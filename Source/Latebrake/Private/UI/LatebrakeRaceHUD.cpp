#include "UI/LatebrakeRaceHUD.h"

#include "UI/HudLayout.h"
#include "UI/GarageShowroomSchematic.h"
#include "UI/GarageShowroomQuickView.h"
#include "UI/GaragePointerArbitration.h"
#include "UI/HudButtonCaptionFit.h"
#include "UI/GarageAppearanceGlyph.h"
#include "UI/GarageShowroomLane.h"
#include "UI/HudInstrumentCluster.h"
#include "UI/HudRaceRadar.h"
#include "UI/HudInstrumentDriveBadge.h"
#include "UI/NitroHudReadout.h"
#include "UI/RaceGateProgressGauge.h"
#include "Garage/GarageCatalogView.h"
#include "Garage/GaragePurchasePlanner.h"
#include "Garage/GarageComparisonView.h"
#include "Garage/GarageLookShareCode.h"
#include "Garage/GaragePaletteLegibility.h"
#include "Career/CareerRoadmap.h"
#include "Vehicles/VehicleBodyKitRecipe.h"
#include "Vehicles/VehiclePaintRecipe.h"
#include "UI/HudVerticalPlan.h"
#include "UI/HudTelemetryPriority.h"
#include "UI/HudTextBounds.h"
#include "UI/HudDetailTextFlow.h"
#include "UI/HudMenuVerticalPlan.h"
#include "UI/HudMenuReadablePanel.h"
#include "Racing/FinishedRaceInsights.h"
#include "Racing/RecentLapReview.h"
#include "Racing/RecentLapPaceStatistics.h"
#include "Racing/CleanLapPaceReview.h"
#include "Racing/BestSectorReview.h"
#include "Racing/SampledDrivingReview.h"
#include "Racing/DrivingCoachReview.h"
#include "Racing/DrivingCoachPracticeGoals.h"
#include "Racing/DrivingCoachIntegrity.h"
#include "Racing/DrivingCoachFocusAreas.h"
#include "Racing/LiveRacePaceProjection.h"
#include "Racing/GateAwareRacePace.h"
#include "Racing/TimeAttackPersonalBestTarget.h"
#include "Racing/QuickRaceRecordReview.h"
#include "Racing/RivalFinishObservation.h"
#include "Racing/RivalSameSegmentOrder.h"
#include "Racing/CurrentLapPotential.h"
#include "Racing/LiveSectorTarget.h"
#include "UI/TouchControlLayout.h"
#include "Track/CircuitMap.h"
#include "Track/RaceMiniMap.h"
#include "Track/CircuitRouteAdvisor.h"
#include "Engine/Engine.h"
#include "CoreGlobals.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Game/LatebrakeRaceGameMode.h"
#include "GameFramework/PlayerController.h"
#include "Vehicles/LatebrakeCarPawn.h"
#include "Vehicles/VehicleVisualPlaytestReadout.h"

void ALatebrakeRaceHUD::ScrollMenuDetails(int direction)
{
    // Called exclusively from a newly admitted keyboard/touch action while
    // the paused menu owns focus. No game-state authority is mutated here.
    if (direction > 0)
    {
        MenuPager.Next();
    }
    else if (direction < 0)
    {
        MenuPager.Previous();
    }
}

bool ALatebrakeRaceHUD::TryScrollMenuMouse(
    double x, double y, int direction)
{
#if PLATFORM_ANDROID
    return false;
#else
    const ALatebrakeRaceGameMode* Mode = GetWorld()
        ? GetWorld()->GetAuthGameMode<ALatebrakeRaceGameMode>() : nullptr;
    if (!Canvas || !Mode || !Mode->IsMenuOpen())
    {
        return false;
    }
    const double width = static_cast<double>(Canvas->SizeX);
    const double height = static_cast<double>(Canvas->SizeY);
    const auto hud = latebrake::CalculateHudLayout(width, height);
    auto zone = latebrake::CalculateDesktopMenuWheelZone(
        width, height, hud, false, true);
    const auto lane = latebrake::CalculateGarageShowroomLane(
        width, height, hud, false, true, Mode->GetMenuPage());
    if (lane.Valid)
        zone.Width = FMath::Min(zone.Width, lane.TextWidth);
    const auto available = latebrake::AvailableDesktopMenuDetails(
        Mode->GetMenuPage(), MenuPager);
    if (!latebrake::AdmitDesktopMenuWheel(
        zone, x, y, direction, available))
    {
        return false;
    }
    return direction == 1 ? MenuPager.Next() : MenuPager.Previous();
#endif
}

void ALatebrakeRaceHUD::CloseGaragePalette()
{
    GaragePalette = {};
    PresentedGaragePalette = {};
    GaragePaletteFocus = -1;
    DrawnGaragePaletteFocus = -1;
}

bool ALatebrakeRaceHUD::ToggleGaragePalette(latebrake::GarageLookLayer Layer)
{
    auto* Mode = GetWorld()
        ? GetWorld()->GetAuthGameMode<ALatebrakeRaceGameMode>() : nullptr;
    if (!Canvas || !Mode || !Mode->CanCustomizeGarage() ||
        latebrake::GarageLookChoiceCount(Layer) <= 0)
    {
        CloseGaragePalette();
        return true; // blocked input is not a request to cycle
    }
    const double W = Canvas->SizeX, H = Canvas->SizeY;
    const auto Hud = latebrake::CalculateHudLayout(W, H);
    const auto Lane = latebrake::CalculateGarageShowroomLane(
        W,H,Hud,false,Mode->IsMenuOpen(),Mode->GetMenuPage());
    if (!latebrake::CalculateGaragePaletteLayout(Lane,W,H,Hud,Layer).Valid)
    {
        CloseGaragePalette();
        return false; // retain established cycle behavior on compact layouts
    }
    const int32 Viewed = Mode->GetGaragePreviewVehicleId();
    const auto Look = Mode->GetGaragePreviewLook();
    if (GaragePalette.Matches(Viewed, Look, true) && GaragePalette.Layer == Layer)
    {
        CloseGaragePalette();
        return true;
    }
    if (!Mode->BeginGarageAppearancePreview())
    {
        CloseGaragePalette();
        return true;
    }
    // Reject stale mouse confirmation cards before the next HUD frame.
    PresentedGarageOffers = {};
    GaragePalette = {true, Viewed, Look, Layer};
    GaragePaletteFocus = latebrake::InitialGaragePaletteFocus(GaragePalette);
    DrawnGaragePaletteFocus = -1;
    PresentedGaragePalette = {};
    return true;
}

bool ALatebrakeRaceHUD::AdvanceGaragePaletteLayer()
{
#if PLATFORM_ANDROID
    return false;
#else
    const auto* Mode = GetWorld()
        ? GetWorld()->GetAuthGameMode<ALatebrakeRaceGameMode>() : nullptr;
    if (!Mode || !Mode->IsMenuOpen() ||
        Mode->GetMenuPage() != latebrake::MenuPage::Garage)
        return false;
    const auto Layer = GaragePalette.Matches(Mode->GetGaragePreviewVehicleId(),
        Mode->GetGaragePreviewLook(),Mode->CanCustomizeGarage())
        ? latebrake::NextGaragePaletteLayer(GaragePalette.Layer)
        : latebrake::GarageLookLayer::Paint;
    // Even a blocked or too-small Garage consumes this contextual command.
    // It must not fall through to an unrelated career action.
    ToggleGaragePalette(Layer);
    return true;
#endif
}

bool ALatebrakeRaceHUD::HandleGaragePaletteNavigation(
    latebrake::GaragePaletteNavigationInput Input)
{
    if (!GaragePalette.Open) return false;
    const auto* Mode = GetWorld()
        ? GetWorld()->GetAuthGameMode<ALatebrakeRaceGameMode>() : nullptr;
    if (!Mode || !Canvas || !GaragePalette.Matches(
        Mode->GetGaragePreviewVehicleId(),Mode->GetGaragePreviewLook(),
        Mode->CanCustomizeGarage()))
    {
        CloseGaragePalette();
        return true;
    }
    const double W=Canvas->SizeX,H=Canvas->SizeY;
    const auto Hud=latebrake::CalculateHudLayout(W,H);
    const auto Lane=latebrake::CalculateGarageShowroomLane(
        W,H,Hud,false,Mode->IsMenuOpen(),Mode->GetMenuPage());
    const auto Layout=latebrake::CalculateGaragePaletteLayout(
        Lane,W,H,Hud,GaragePalette.Layer);
    const auto Decision=latebrake::NavigateGaragePalette(
        GaragePalette,Layout,PresentedGaragePalette,
        GaragePaletteFocus,DrawnGaragePaletteFocus,Input);
    switch (Decision.Effect)
    {
    case latebrake::GaragePaletteNavigationEffect::Move:
        GaragePaletteFocus=Decision.Choice;
        break;
    case latebrake::GaragePaletteNavigationEffect::Confirm:
        ApplyGaragePaletteChoice(latebrake::GaragePaletteChoiceAction(Decision.Choice));
        break;
    case latebrake::GaragePaletteNavigationEffect::Cancel:
        CloseGaragePalette();
        break;
    default: break;
    }
    // An open chooser owns these inputs even before its first draw.
    return true;
}

void ALatebrakeRaceHUD::ApplyGaragePaletteChoice(latebrake::DesktopMenuMouseAction Action)
{
    auto* Mode = GetWorld()
        ? GetWorld()->GetAuthGameMode<ALatebrakeRaceGameMode>() : nullptr;
    const auto Session = GaragePalette;
    const int Choice = latebrake::GaragePaletteChoiceIndex(Action);
    // Recompute at the final mutation boundary, not just during hit test.
    // Resize, focus loss, ownership changes or stale draw receipts must
    // never select an invisible option even if an input handler is called.
    bool bPresented = false;
    if (Mode && Canvas && Choice >= 0 &&
        Session.Matches(Mode->GetGaragePreviewVehicleId(),
            Mode->GetGaragePreviewLook(),Mode->CanCustomizeGarage()))
    {
        const double W=Canvas->SizeX,H=Canvas->SizeY;
        const auto Hud=latebrake::CalculateHudLayout(W,H);
        const auto Lane=latebrake::CalculateGarageShowroomLane(
            W,H,Hud,false,Mode->IsMenuOpen(),Mode->GetMenuPage());
        const auto Layout=latebrake::CalculateGaragePaletteLayout(
            Lane,W,H,Hud,Session.Layer);
        bPresented=latebrake::CanClickPresentedGaragePalette(
            PresentedGaragePalette,Session,Layout,Action);
    }
    CloseGaragePalette();
    if (Mode && bPresented)
        Mode->GarageChooseAppearance({Session.VehicleId,Session.Look,Session.Layer,Choice});
}

latebrake::DesktopMenuMouseAction ALatebrakeRaceHUD::HitTestMenuMouse(
    double x, double y) const
{
#if PLATFORM_ANDROID
    return latebrake::DesktopMenuMouseAction::None;
#else
    const ALatebrakeRaceGameMode* Mode = GetWorld()
        ? GetWorld()->GetAuthGameMode<ALatebrakeRaceGameMode>() : nullptr;
    if (!Canvas || !Mode || !Mode->IsMenuOpen())
    {
        return latebrake::DesktopMenuMouseAction::None;
    }
    const double width = static_cast<double>(Canvas->SizeX);
    const double height = static_cast<double>(Canvas->SizeY);
    const auto buttons = latebrake::CalculateDesktopMenuMouseLayout(
        width, height, latebrake::CalculateHudLayout(width, height),
        false, true);
    const auto availability = latebrake::AvailableDesktopMenuActions(
        Mode->GetMenuPage(), MenuPager, Mode->CanEquipGarageViewed());
    // Style buttons exist only on the actual visible Garage page.
    const auto style = latebrake::CalculateGarageStyleMouseLayout(
        width, height, latebrake::CalculateHudLayout(width, height),
        false, true, Mode->GetMenuPage());
    // Same six-chip geometry is used by DrawHUD and input hit tests.
    if (Mode->GetMenuPage() == latebrake::MenuPage::Garage)
    {
        const auto hud = latebrake::CalculateHudLayout(width, height);
        const auto lane = latebrake::CalculateGarageShowroomLane(
            width, height, hud, false, true, Mode->GetMenuPage());
        const auto orbit = latebrake::CalculateGarageOrbitButtons(lane, width, height, hud);
        const auto* car = PlayerOwner
            ? Cast<ALatebrakeCarPawn>(PlayerOwner->GetPawn()) : nullptr;
        const auto diagram = latebrake::CalculateGarageSchematic(
            width, height, hud, style, Mode->GetGaragePreviewVehicleId(),
            Mode->GetGaragePreviewLook());
        const auto quick = latebrake::CalculateGarageQuickViewLayout(diagram);
        const auto purchase = latebrake::CalculateGaragePurchaseMouseLayout(
            lane, width, height, hud);
        const auto offers = Mode->GetGaragePurchasePanel();
        const latebrake::GaragePointerPermissions permission{
            availability, Mode->CanBrowseGarage(), Mode->CanCustomizeGarage(),
            car && car->CanSelectGarageCameraOrbit(),
            {purchase.Valid && offers[0].Enabled() && latebrake::CanClickPresentedGarageOffer(
                PresentedGarageOffers[0], purchase.Buttons[0], offers[0]),
             purchase.Valid && offers[1].Enabled() && latebrake::CanClickPresentedGarageOffer(
                PresentedGarageOffers[1], purchase.Buttons[1], offers[1]),
             purchase.Valid && offers[2].Enabled() && latebrake::CanClickPresentedGarageOffer(
                PresentedGarageOffers[2], purchase.Buttons[2], offers[2])}};
        latebrake::GaragePointerClaim paletteClaim{};
        if (GaragePalette.Matches(Mode->GetGaragePreviewVehicleId(),
            Mode->GetGaragePreviewLook(),Mode->CanCustomizeGarage()))
        {
            const auto paletteLayout = latebrake::CalculateGaragePaletteLayout(
                lane,width,height,hud,GaragePalette.Layer);
            const auto paletteAction = latebrake::HitTestGaragePalette(paletteLayout,x,y);
            if (latebrake::GaragePaletteBlocksUnderlyingPointer(
                    true,paletteLayout,x,y,paletteAction))
                return latebrake::DesktopMenuMouseAction::None;
            paletteClaim = {paletteAction, paletteAction != latebrake::DesktopMenuMouseAction::None &&
                latebrake::CanClickPresentedGaragePalette(
                    PresentedGaragePalette,GaragePalette,paletteLayout,paletteAction)};
        }
        return latebrake::ResolveGaragePointerClaims(
            latebrake::CollectGaragePointerClaims(buttons, style, quick, orbit, purchase,
                x, y, permission, paletteClaim));
    }
    return latebrake::HitTestDesktopMenuMouse(buttons, x, y,
        availability);
#endif
}

void ALatebrakeRaceHUD::DrawHUD()
{
    Super::DrawHUD();
    PresentedGarageCards={};
    PresentedMainMenu={};
    PresentedCareerCards={};
    PresentedGarageOffers = {};
    PresentedGaragePalette = {};
    PresentedReplay={};
    PresentedReplayAttempt=0;
    PresentedSector={};
    PresentedSectorRevision=0;
    PresentedSettings={};
    PresentedQuickRace={};
    PresentedTrial={};
    PresentedPractice={};
    PresentedLapMotion={};
    DrawnGaragePaletteFocus = -1;
    if (!GEngine || !PlayerOwner || !Canvas)
    {
        CloseGaragePalette();
        ReplayViewer.Reset();
        SectorViewer.Reset();
        return;
    }

    const ALatebrakeRaceGameMode* Mode = GetWorld()->GetAuthGameMode<ALatebrakeRaceGameMode>();
    const ALatebrakeCarPawn* Car = Cast<ALatebrakeCarPawn>(PlayerOwner->GetPawn());
    if (!Mode || !Car)
    {
        WrongWayHint.Reset();
        StuckHint.Reset();
        OffTrackHint.Reset();
        RivalProximityHint.Reset();
        RivalRelativeMotionHint.Reset();
        LastWayfindingPawn.Reset();
        MenuPager.Reset();
        CloseGaragePalette();
        ReplayViewer.Reset();
        SectorViewer.Reset();
        return;
    }

    if (!GaragePalette.Matches(Mode->GetGaragePreviewVehicleId(),
        Mode->GetGaragePreviewLook(),Mode->CanCustomizeGarage()))
        CloseGaragePalette();

    bool bTouchHUD = false;
#if PLATFORM_ANDROID
    bTouchHUD = true;
#endif
    const auto HudSizing=latebrake::ResolveHudScalePreference(
        Canvas->SizeX,Canvas->SizeY,Mode->GetHudScalePreference(),Mode->IsMenuOpen(),bTouchHUD);
    const latebrake::HudLayout Layout=HudSizing.Layout;
    const bool bCompact=Layout.Compact || bTouchHUD;
    const latebrake::HudVerticalPlan VerticalPlan =
        latebrake::CalculateHudVerticalPlan(
            static_cast<double>(Canvas->SizeX),
            static_cast<double>(Canvas->SizeY), Layout, bTouchHUD);

    // On Android, reserve the entire right-hand touch-action column.
    // Width is measured with the *actual* Unreal font and DrawText scale,
    // not a guessed fixed character count. Binary-search only the first
    // visible glyph units when a message exceeds the protected lane.
    const latebrake::HudTextBounds HorizontalBounds =
        latebrake::CalculateHudTextBounds(
            static_cast<double>(Canvas->SizeX),
            static_cast<double>(Canvas->SizeY), Layout, bTouchHUD);
    // A distinct desktop-only dashboard reserves a right-side text lane.
    // Its values are observational: they never affect physics or awards.
    const latebrake::HudInstrumentCluster Instruments =
        latebrake::CalculateHudInstrumentCluster(
            static_cast<double>(Canvas->SizeX),
            static_cast<double>(Canvas->SizeY),
            Layout, bTouchHUD, Mode->IsMenuOpen(), Mode->GetRace().IsFinished(),
            static_cast<double>(Car->GetSpeedKmH()),
            Car->GetNitroBoost().ChargeFraction(),
            Car->GetEngineHeat().HeatFraction(),
            Car->GetCollisionDamage().DamageFraction());
    const auto RadarLayout=latebrake::CalculateHudRaceRadarLayout(
        Canvas->SizeX,Canvas->SizeY,Layout,HorizontalBounds,Instruments,bTouchHUD,
        Mode->IsMenuOpen(),Mode->GetRace().IsFinished());
    const auto DriveCommandPanel=latebrake::CalculateHudDriveCommandPanel(
        Canvas->SizeX,Canvas->SizeY,Instruments,RadarLayout,
        Mode->GetHudTelemetryMode()==latebrake::HudTelemetryMode::Detailed);
    const latebrake::DesktopMenuMouseLayout MouseMenu =
        latebrake::CalculateDesktopMenuMouseLayout(
            static_cast<double>(Canvas->SizeX),
            static_cast<double>(Canvas->SizeY),
            Layout, bTouchHUD, Mode->IsMenuOpen());
    const latebrake::GarageStyleMouseLayout GarageStyleMenu =
        latebrake::CalculateGarageStyleMouseLayout(
            static_cast<double>(Canvas->SizeX),
            static_cast<double>(Canvas->SizeY),
            Layout, bTouchHUD, Mode->IsMenuOpen(), Mode->GetMenuPage());
    // Both the instruments and the interactive menu dock own distinct
    // right-hand lanes; truncate measured text before either rectangle.
    const double InstrumentTextWidth = Instruments.Visible
        ? FMath::Min(HorizontalBounds.MaxWidthPixels,
            Instruments.Panel.X - HorizontalBounds.Left -
                16.0 * Instruments.Scale)
        : HorizontalBounds.MaxWidthPixels;
    const auto ShowroomLane = latebrake::CalculateGarageShowroomLane(
        Canvas->SizeX, Canvas->SizeY, Layout, bTouchHUD,
        Mode->IsMenuOpen(), Mode->GetMenuPage());
    const double RadarSafeTextWidth=RadarLayout.Valid
        ? FMath::Min(InstrumentTextWidth,RadarLayout.Panel.X-HorizontalBounds.Left-12.0*Layout.Scale)
        : InstrumentTextWidth;
    const double DockSafeTextWidth = MouseMenu.Valid
        ? FMath::Min(RadarSafeTextWidth,
            MouseMenu.Left - HorizontalBounds.Left - 12.0 * Layout.Scale)
        : RadarSafeTextWidth;
    const double SafeTextWidth = ShowroomLane.Valid
        ? FMath::Min(DockSafeTextWidth, ShowroomLane.TextWidth)
        : DockSafeTextWidth;
    const auto FitHudText = [&](const FString& Value, UFont* Font,
                                float TextScale) -> FString
    {
        if (!HorizontalBounds.Valid || !Font || Value.IsEmpty() ||
            !FMath::IsFinite(TextScale) || TextScale <= 0.f)
        {
            return {};
        }
        const auto Measure = [&](const FString& Text) -> double
        {
            float MeasuredWidth = 0.f;
            float MeasuredHeight = 0.f;
            GetTextSize(Text, MeasuredWidth, MeasuredHeight, Font, TextScale);
            return static_cast<double>(MeasuredWidth);
        };
        const FString Suffix(TEXT("..."));
        const int32 Prefix = latebrake::ChooseHudTextPrefix(
            Value.Len(), SafeTextWidth,
            Measure(Value), Measure(Suffix),
            [&](int32 Units) -> double
            {
                return Measure(Value.Left(Units) + Suffix);
            });
        if (Prefix < 0)
        {
            return {};
        }
        if (Prefix == Value.Len())
        {
            return Value;
        }
        int32 SafePrefix = Prefix;
        // Avoid cutting UTF-16 surrogate pairs on mobile builds. The
        // existing HUD language is ASCII, but user-facing car names may
        // eventually contain supplementary Unicode characters.
        if (SafePrefix > 0 && SafePrefix < Value.Len())
        {
            const uint32 Previous = static_cast<uint32>(Value[SafePrefix - 1]);
            const uint32 Following = static_cast<uint32>(Value[SafePrefix]);
            if (Previous >= 0xD800u && Previous <= 0xDBFFu &&
                Following >= 0xDC00u && Following <= 0xDFFFu)
            {
                --SafePrefix;
            }
        }
        return Value.Left(SafePrefix) + Suffix;
    };

    const latebrake::RaceProgress& Race = Mode->GetRace();

    if (Mode->IsMenuOpen())
    {
        // This is a functional asset-free development UI, NOT a polished
        // production UMG menu. Navigation stays paused and cannot steer.
        const float UIScale = static_cast<float>(Layout.Scale);
        const float X = static_cast<float>(Layout.Left);
        float Y = static_cast<float>(Layout.Top);
        const latebrake::HudMenuVerticalPlan MenuPlan =
            latebrake::CalculateHudMenuVerticalPlan(
                static_cast<double>(Canvas->SizeX),
                static_cast<double>(Canvas->SizeY), Layout, bTouchHUD);
        int32 DrawnMenuRows = 0;
        bool bMenuOverflow = false;
        const FLinearColor White(0.96f, 0.97f, 1.f);
        const FLinearColor Gold(1.f, 0.73f, 0.17f);

        // The live 3D scene may be visually busy behind fine menu type.
        // A responsive high-contrast backing uses the exact font-measured
        // left menu lane, not the desktop button or Android touch lanes.
        // Draw BEFORE the pinned heading and paginated details; no input
        // rectangles, saved state, game clock or credit transactions change.
        const latebrake::HudMenuReadablePanel ReadablePanel =
            latebrake::CalculateHudMenuReadablePanel(
                static_cast<double>(Canvas->SizeX),
                static_cast<double>(Canvas->SizeY),
                Layout, MenuPlan, SafeTextWidth, true);
        if (ReadablePanel.Valid)
        {
            const float BX = static_cast<float>(ReadablePanel.X);
            const float BY = static_cast<float>(ReadablePanel.Y);
            const float BW = static_cast<float>(ReadablePanel.Width);
            const float BH = static_cast<float>(ReadablePanel.Height);
            DrawRect(FLinearColor(0.025f, 0.045f, 0.075f, 0.94f),
                BX, BY, BW, BH);
            DrawRect(FLinearColor(0.075f, 0.12f, 0.19f, 0.98f),
                BX, BY, BW,
                static_cast<float>(ReadablePanel.HeaderHeight));
            DrawRect(Gold, BX, BY, 3.f * UIScale, BH);
            DrawRect(FLinearColor(0.18f, 0.29f, 0.39f, 0.95f),
                BX, BY + BH - 2.f * UIScale, BW, 2.f * UIScale);
        }

        // Keep the central scene clear; the two-dimensional schematic and
        // existing car selectors stay in the right dock, not over the mesh.
        const auto PurchaseButtons = latebrake::CalculateGaragePurchaseMouseLayout(
            ShowroomLane, Canvas->SizeX, Canvas->SizeY, Layout);
        if (ShowroomLane.Valid && Car->IsGarageCameraViewPresented())
        {
            const auto& A = ShowroomLane.Aperture;
            DrawText(TEXT("LIVE 3D | F4 ORBIT"), Gold,
                static_cast<float>(A.X),
                static_cast<float>(PurchaseButtons.Valid ?
                    PurchaseButtons.Buttons[0].Bounds.Y - 19.0 * Layout.Scale :
                    A.Y - 24.0 * Layout.Scale),
                GEngine->GetSmallFont(), 0.78f * UIScale);
        }

        // Use the same actual-font fit for every desktop control. The
        // optional right accessory is reserved before text is measured.
        const auto DrawButtonCaption = [&](const FString& Caption,
            const FString& ShortCaption, const latebrake::DesktopMenuMouseRect& Bounds,
            const FLinearColor& Ink, float PreferredScale, double AccessoryWidth) -> bool
        {
            UFont* Font = GEngine->GetSmallFont();
            if (!Font || Caption.IsEmpty()) return false;
            const auto Fit = latebrake::FitHudButtonCaption(Bounds, PreferredScale,
                6.0 * Layout.Scale, 3.0 * Layout.Scale, AccessoryWidth,
                !ShortCaption.IsEmpty(), [&](bool bShort, double Scale)
                {
                    float TW = 0.f, TH = 0.f;
                    GetTextSize(bShort ? ShortCaption : Caption, TW, TH,
                        Font, static_cast<float>(Scale));
                    return latebrake::HudCaptionExtent{TW, TH};
                });
            if (!Fit.Valid) return false;
            DrawText(Fit.ShortCaption ? ShortCaption : Caption, Ink,
                static_cast<float>(Fit.X), static_cast<float>(Fit.Y),
                Font, static_cast<float>(Fit.Scale));
            return true;
        };
        if (PurchaseButtons.Valid)
        {
            const auto Offers = Mode->GetGaragePurchasePanel();
            // Populate the presentation for synchronous hover evaluation.
            // A target is revoked before returning if either caption fails.
            for (std::size_t i=0; i<Offers.size(); ++i)
                PresentedGarageOffers[i] = {true, PurchaseButtons.Buttons[i].Bounds, Offers[i]};
            float OfferX = 0.f, OfferY = 0.f;
            const auto Hover = PlayerOwner->GetMousePosition(OfferX, OfferY)
                ? HitTestMenuMouse(OfferX, OfferY)
                : latebrake::DesktopMenuMouseAction::None;
            for (std::size_t i=0; i<Offers.size(); ++i)
            {
                const auto& Offer = Offers[i];
                const auto& Button = PurchaseButtons.Buttons[i];
                const auto& R = Button.Bounds;
                const bool bConfirm = Offer.Status == latebrake::GarageOfferStatus::Confirm;
                const bool bEnabled = Offer.Enabled();
                const FLinearColor Ink = !bEnabled
                    ? FLinearColor(0.62f,0.68f,0.75f) : bConfirm ? Gold : White;
                DrawRect(bConfirm ? FLinearColor(0.38f,0.25f,0.07f,0.98f)
                    : Hover==Button.Action && bEnabled
                        ? FLinearColor(0.19f,0.31f,0.43f,0.98f)
                        : FLinearColor(0.06f,0.10f,0.16f,0.96f),
                    static_cast<float>(R.X),static_cast<float>(R.Y),
                    static_cast<float>(R.Width),static_cast<float>(R.Height));
                FString Title = i==0 ? (Offer.Subject>=0
                    ? FString(UTF8_TO_TCHAR(latebrake::GarageState::Definition(Offer.Subject).Name))
                    : FString(TEXT("ALL CARS")))
                    : i==1 ? FString(TEXT("ENGINE")) : FString(TEXT("GRIP"));
                FString Status;
                switch (Offer.Status)
                {
                case latebrake::GarageOfferStatus::Preview:
                    Status=FString::Printf(TEXT("%d CR"),Offer.Price); break;
                case latebrake::GarageOfferStatus::Confirm:
                    Status=FString::Printf(TEXT("CONFIRM %.1fs"),Offer.SecondsRemaining); break;
                case latebrake::GarageOfferStatus::NeedCredits:
                    Status=FString::Printf(TEXT("NEED %d"),Offer.Shortfall); break;
                case latebrake::GarageOfferStatus::Complete:
                    Status=TEXT("MAX"); break;
                default: Status=TEXT("LOCKED"); break;
                }
                const latebrake::DesktopMenuMouseRect Upper{R.X,R.Y,R.Width,R.Height*0.5};
                const latebrake::DesktopMenuMouseRect Lower{R.X,R.Y+R.Height*0.5,R.Width,R.Height*0.5};
                const bool bTitleDrawn = DrawButtonCaption(Title,FString(),Upper,Ink,0.72f*UIScale,0.0);
                const bool bStatusDrawn = DrawButtonCaption(Status,bConfirm ? FString(TEXT("CONFIRM")) : FString(),
                    Lower,Ink,0.68f*UIScale,0.0);
                PresentedGarageOffers[i].Visible = bTitleDrawn && bStatusDrawn;
            }
        }
        // Direct choice overlay is a temporary showroom panel. The same
        // layout is used for rendering and hit admission; the car is
        // revealed again immediately after an explicit choice or close.
        if (GaragePalette.Open)
        {
            const auto Palette = latebrake::CalculateGaragePaletteLayout(
                ShowroomLane,Canvas->SizeX,Canvas->SizeY,Layout,GaragePalette.Layer);
            if (!Palette.Valid)
                CloseGaragePalette();
            else
            {
                PresentedGaragePalette.Session = GaragePalette;
                PresentedGaragePalette.Layout = Palette;
                const auto& P = Palette.Panel;
                DrawRect(FLinearColor(0.025f,0.045f,0.075f,0.98f),
                    P.X,P.Y,P.Width,P.Height);
                DrawRect(Gold,P.X,P.Y,P.Width,3.f*UIScale);
                const auto& Close = Palette.Close.Bounds;
                const auto& Header=Palette.NextLayer.Bounds;
                const FString HeaderText = GaragePalette.Layer == latebrake::GarageLookLayer::Paint
                    ? TEXT("CHOOSE PAINT") : GaragePalette.Layer == latebrake::GarageLookLayer::Stripe
                    ? TEXT("CHOOSE STRIPES") : GaragePalette.Layer == latebrake::GarageLookLayer::Preset
                    ? TEXT("CHOOSE FULL LOOK") : TEXT("CHOOSE RIMS");
                DrawRect(FLinearColor(0.14f,0.20f,0.29f,0.98f),
                    Header.X,Header.Y,Header.Width,Header.Height);
                PresentedGaragePalette.NextLayerVisible=DrawButtonCaption(
                    HeaderText+TEXT(" >"),FString(TEXT("NEXT STYLE >")),
                    Header,Gold,0.78f*UIScale,0.0);
                DrawRect(FLinearColor(0.14f,0.20f,0.29f,0.98f),Close.X,Close.Y,Close.Width,Close.Height);
                PresentedGaragePalette.CloseVisible =
                    DrawButtonCaption(FString(TEXT("CLOSE")),FString(TEXT("X")),Close,White,0.76f*UIScale,0.0);
                float PX=0.f,PY=0.f;
                const auto Hover = PlayerOwner->GetMousePosition(PX,PY)
                    ? latebrake::HitTestGaragePalette(Palette,PX,PY)
                    : latebrake::DesktopMenuMouseAction::None;
                for (int32 i=0;i<Palette.Count;++i)
                {
                    const auto Choice = latebrake::DescribeGaragePaletteChoice(
                        GaragePalette.VehicleId,GaragePalette.Look,GaragePalette.Layer,i);
                    const auto& Button = Palette.Choices[static_cast<std::size_t>(i)];
                    const auto& R = Button.Bounds;
                    const bool bSelected = Choice.Selected;
                    const bool bFocused = GaragePaletteFocus == i;
                    const FLinearColor FocusInk(0.25f,0.84f,0.96f,1.f);
                    const FLinearColor Ink = bSelected ? Gold : White;
                    DrawRect(bSelected ? FLinearColor(0.27f,0.21f,0.09f,0.99f)
                        : Hover==Button.Action ? FLinearColor(0.19f,0.31f,0.43f,0.99f)
                        : FLinearColor(0.08f,0.13f,0.20f,0.99f),R.X,R.Y,R.Width,R.Height);
                    DrawRect(Ink,R.X,R.Y,3.f*UIScale,R.Height);
                    if (bFocused)
                    {
                        // Focus and active appearance are independent:
                        // the focused card gets a full high-contrast outline.
                        const float Edge=FMath::Max(2.f,2.f*UIScale);
                        DrawRect(FocusInk,R.X,R.Y,R.Width,Edge);
                        DrawRect(FocusInk,R.X,R.Y+R.Height-Edge,R.Width,Edge);
                        DrawRect(FocusInk,R.X+R.Width-Edge,R.Y,Edge,R.Height);
                    }
                    const float Chip = FMath::Clamp(15.f*UIScale,10.f,18.f);
                    const float CX = static_cast<float>(R.X+R.Width-Chip-6.f*UIScale);
                    const float CY = static_cast<float>(R.Y+0.5*(R.Height-Chip));
                    const bool bPaint = GaragePalette.Layer == latebrake::GarageLookLayer::Paint;
                    double Accessory = Chip+6.f*UIScale;
                    bool bPreviewDrawn = true;
                    if (bPaint)
                        DrawRect(FLinearColor(Choice.Swatch.R,Choice.Swatch.G,Choice.Swatch.B,1.f),
                            CX,CY,Chip,Chip);
                    else
                    {
                        // These are bounded schematics of the selected
                        // roof stripes or authored alloy faces, NOT GPU captures.
                        const auto Decision = latebrake::PreviewGarageDirectAppearance(
                            GaragePalette.VehicleId,GaragePalette.Look,
                            {GaragePalette.VehicleId,GaragePalette.Look,GaragePalette.Layer,i});
                        const double IconSize = FMath::Min(R.Height-10.0,48.0*Layout.Scale);
                        const latebrake::DesktopMenuMouseRect IconBounds{
                            R.X+R.Width-IconSize-6.0*Layout.Scale,
                            R.Y+(R.Height-IconSize)*0.5,IconSize,IconSize};
                        const auto Glyph = latebrake::CalculateGarageAppearanceGlyph(
                            IconBounds,GaragePalette.VehicleId,Decision.Result,GaragePalette.Layer);
                        bPreviewDrawn = Glyph.Valid;
                        if (Glyph.Valid)
                        {
                            Accessory = IconSize+6.0*Layout.Scale;
                            const auto Color = [&](latebrake::GarageGlyphInk Kind)
                            {
                                const auto RGB = latebrake::GarageGlyphColor(
                                    Kind,Glyph.VehicleId,Glyph.Look);
                                return FLinearColor(static_cast<float>(RGB.R),
                                    static_cast<float>(RGB.G),static_cast<float>(RGB.B),1.f);
                            };
                            DrawRect(FLinearColor(0.22f,0.27f,0.33f,1.f),
                                IconBounds.X,IconBounds.Y,IconBounds.Width,IconBounds.Height);
                            for (std::size_t j=0;j<Glyph.RectCount;++j)
                            {
                                const auto& Piece=Glyph.Rects[j];
                                const auto& B=Piece.Bounds;
                                DrawRect(Color(Piece.Ink),B.X,B.Y,B.Width,B.Height);
                            }
                            for (std::size_t j=0;j<Glyph.LineCount;++j)
                            {
                                const auto& L=Glyph.Lines[j];
                                DrawLine(L.A.X,L.A.Y,L.B.X,L.B.Y,Color(L.Ink),L.Thickness);
                            }
                        }
                    }
                    const latebrake::DesktopMenuMouseRect Title{
                        R.X,R.Y,R.Width,R.Height*0.60};
                    const latebrake::DesktopMenuMouseRect Footer{
                        R.X,R.Y+R.Height*0.60,R.Width,R.Height*0.40};
                    const bool bTitle = DrawButtonCaption(
                        FString(UTF8_TO_TCHAR(Choice.Label)),FString(UTF8_TO_TCHAR(Choice.ShortLabel)),
                        Title,Ink,0.76f*UIScale,Accessory);
                    FString Tag = bSelected ? TEXT("ACTIVE") : Choice.Factory ? TEXT("FACTORY") : TEXT("SELECT");
                    if(GaragePalette.Layer==latebrake::GarageLookLayer::Preset &&
                        i>=0 && i<latebrake::GaragePresetOptions)
                    {
                        const auto Look=latebrake::GarageLookPresets[static_cast<std::size_t>(i)].Look;
                        Tag=FString::Printf(TEXT("%s | %s"),*Tag,
                            UTF8_TO_TCHAR(latebrake::GarageLookChoiceName(
                                latebrake::GarageLookLayer::Wheels,Look.Wheels)));
                    }
                    const bool bTag = DrawButtonCaption(Tag,FString(),Footer,Ink,0.62f*UIScale,Accessory);
                    PresentedGaragePalette.ChoiceVisible[static_cast<std::size_t>(i)] = bTitle && bTag && bPreviewDrawn;
                    if (bFocused && bTitle && bTag && bPreviewDrawn)
                        DrawnGaragePaletteFocus = i;
                }
            }
        }
        const auto OrbitButtons = latebrake::CalculateGarageOrbitButtons(
            ShowroomLane, Canvas->SizeX, Canvas->SizeY, Layout);
        if (OrbitButtons.Valid)
        {
            const bool bCanOrbit = Car->CanSelectGarageCameraOrbit();
            float OrbitMouseX = 0.f, OrbitMouseY = 0.f;
            const auto OrbitHovered = PlayerOwner->GetMousePosition(OrbitMouseX, OrbitMouseY)
                ? HitTestMenuMouse(OrbitMouseX, OrbitMouseY)
                : latebrake::DesktopMenuMouseAction::None;
            for (const auto& Button : OrbitButtons.Buttons)
            {
                const int32 Index = latebrake::GarageOrbitIndex(Button.Action);
                const bool bSelected = Index == Car->GetGarageCameraOrbitIndex();
                const bool bHover = OrbitHovered == Button.Action;
                const auto& R = Button.Bounds;
                const float BX=static_cast<float>(R.X), BY=static_cast<float>(R.Y);
                const float BW=static_cast<float>(R.Width), BH=static_cast<float>(R.Height);
                const FLinearColor Ink = !bCanOrbit
                    ? FLinearColor(0.54f,0.59f,0.64f)
                    : bSelected ? Gold : White;
                DrawRect(bSelected
                    ? FLinearColor(0.27f,0.21f,0.09f,0.95f)
                    : bHover ? FLinearColor(0.19f,0.31f,0.43f,0.95f)
                             : FLinearColor(0.08f,0.13f,0.20f,0.95f),
                    BX,BY,BW,BH);
                DrawRect(Ink,BX,BY,BW,2.f);
                // Measure each caption and fall back to its ordinal on
                // narrow buttons. Never draw across another hit target.
                FString Caption(UTF8_TO_TCHAR(latebrake::GarageOrbitCaption(Index)));
                DrawButtonCaption(Caption, FString::FromInt(Index+1),
                    R, Ink, 0.70f * UIScale, 0.0);
            }
        }

        // Build the logical page first. The former unbounded MenuLine
        // simply discarded overflow, including essential Results details.
        // Keep the title/nav pinned and paginate ALL generated details.
        TArray<TPair<FString, bool>> MenuDetails;
        const auto MenuLine = [&](const FString& Value, bool bAccent = false)
        {
            UFont* Font = GEngine->GetSmallFont();
            if (!MenuPlan.Valid || !HorizontalBounds.Valid ||
                Value.IsEmpty() || !Font || SafeTextWidth <= 0.0)
            {
                return;
            }
            // Page the *complete* measured text. Previously every detail
            // was permanently ellipsized before MenuPager saw the content,
            // making long garage/results descriptions impossible to read.
            const int32 RemainingRows = FMath::Max(0, 1024 - MenuDetails.Num());
            if (RemainingRows <= 0)
            {
                return;
            }
            // Every menu row, including overflow diagnostics, must use
            // the same actual-font bounds as the normal detail rows.
            // A raw diagnostic can overflow a narrow screen even when all
            // wrapped content is correctly measured and paginated.
            const auto AddMeasuredMenuNotice = [&](const TCHAR* Message)
            {
                const FString Notice = FitHudText(Message, Font, UIScale);
                if (!Notice.IsEmpty() && MenuDetails.Num() < 1024)
                {
                    MenuDetails.Emplace(Notice, true);
                }
            };
            // Reserve one diagnostic row and enforce a per-entry cap.
            // A single maliciously long car name or result string must not
            // monopolize all 1024 pager rows and conceal later details.
            const int32 WrapBudget = FMath::Min(32, RemainingRows - 1);
            if (WrapBudget <= 0)
            {
                AddMeasuredMenuNotice(TEXT("DETAIL OMITTED - ROW LIMIT"));
                return;
            }
            const auto Wrapped = latebrake::WrapHudDetailText(
                Value.Len(), SafeTextWidth,
                [&](int Index) -> std::uint32_t
                {
                    return static_cast<std::uint32_t>(Value[Index]);
                },
                [&](int Begin, int Count) -> double
                {
                    float MeasuredWidth = 0.f;
                    float MeasuredHeight = 0.f;
                    GetTextSize(Value.Mid(Begin, Count), MeasuredWidth,
                        MeasuredHeight, Font, UIScale);
                    return static_cast<double>(MeasuredWidth);
                },
                [&](int Begin, int Count)
                {
                    MenuDetails.Emplace(Value.Mid(Begin, Count), bAccent);
                }, WrapBudget);
            if (!Wrapped.Complete)
            {
                // Fail visibly instead of silently discarding information
                // when a glyph cluster cannot fit or the row cap is hit.
                AddMeasuredMenuNotice(
                    TEXT("DETAIL TEXT COULD NOT BE FITTED"));
            }
        };
        if (MenuPlan.Valid)
        {
            const auto DrawPinned = [&](const FString& Text, bool bAccent)
            {
                const FString Fitted = FitHudText(
                    Text, GEngine->GetSmallFont(), UIScale);
                if (!Fitted.IsEmpty() && DrawnMenuRows < MenuPlan.MaxDetailsRows)
                {
                    DrawText(Fitted, bAccent ? Gold : White, X, Y,
                        GEngine->GetSmallFont(), UIScale);
                    ++DrawnMenuRows;
                    Y += 28.f * UIScale;
                }
            };
            DrawPinned(FString::Printf(TEXT("LATEBRAKE / %s"),
                *Mode->GetMenuPageTitle()), true);
            if (Mode->GetMenuPage() == latebrake::MenuPage::Garage)
            {
                // The detail pager can be several screens deep. Purchase
                // confirmation, lock rejection and save rollback feedback
                // must remain visible on EVERY page, without adding a third
                // header row or consuming the small-screen detail budget.
                DrawPinned(Mode->GetGaragePurchaseDisplayFeedback(), true);
                // Keep card browsing independent of all purchase controls.
                const auto VehicleCards=latebrake::CalculateGarageVehicleCardsLayout(
                    Canvas->SizeX,Canvas->SizeY,Layout,MenuPlan,ReadablePanel,
                    SafeTextWidth,Y,DrawnMenuRows,true,bTouchHUD);
                if (DrawGarageVehicleCards(Mode,VehicleCards))
                {
                    DrawnMenuRows+=VehicleCards.ReservedRows;
                    Y=static_cast<float>(VehicleCards.NextDetailY);
                }
                const auto& UnlockRoute=UnlockRouteCache.Read(
                    Mode->GetGarageSnapshot(),Mode->GetGaragePreviewVehicleId());
                const auto UnlockLayout=latebrake::CalculateGarageUnlockRouteLayout(
                    Layout,MenuPlan,ReadablePanel,SafeTextWidth,Y,DrawnMenuRows,
                    UnlockRoute.Count,true,bTouchHUD);
                if (DrawGarageUnlockRoute(UnlockLayout,UnlockRoute))
                {
                    DrawnMenuRows+=UnlockLayout.ReservedRows;
                    Y=static_cast<float>(UnlockLayout.NextDetailY);
                }
                // Keep the performance comparison in the left menu lane;
                // it must never cover the showroom or a purchase target.
                const auto ComparisonLayout=latebrake::CalculateGarageComparisonPanelLayout(
                    Layout,MenuPlan,ReadablePanel,SafeTextWidth,Y,DrawnMenuRows,
                    true,bTouchHUD);
                const auto Comparison=latebrake::ReadGarageComparisonPanel(
                    GarageCatalogue.Read(Mode->GetGarageSnapshot()),
                    Mode->GetGaragePreviewVehicleId());
                if (DrawGarageComparisonPanel(ComparisonLayout,Comparison))
                {
                    DrawnMenuRows+=ComparisonLayout.ReservedRows;
                    Y=static_cast<float>(ComparisonLayout.NextDetailY);
                }
            }
            else
            {
                DrawPinned(bTouchHUD
                    ? TEXT("UP/DOWN DETAILS | NEXT MENU | SELECT")
                    : TEXT("TAB CLOSE | PAGE UP/DOWN MENU | UP/DOWN DETAILS | ENTER"),
                    false);
            }
            if (Mode->GetMenuPage()==latebrake::MenuPage::Main)
            {
                const auto Dashboard=latebrake::CalculateMainMenuDashboardLayout(
                    Canvas->SizeX,Canvas->SizeY,Layout,MenuPlan,ReadablePanel,
                    SafeTextWidth,Y,DrawnMenuRows,bTouchHUD,Mode->GetMenuPage());
                if (DrawMainMenuDashboard(Mode,Dashboard))
                {
                    DrawnMenuRows+=Dashboard.ReservedRows;
                    Y=static_cast<float>(Dashboard.NextDetailY);
                }
            }
            if (Mode->GetMenuPage()==latebrake::MenuPage::Results)
            {
                const auto OverviewLayout=latebrake::CalculateResultsOverviewLayout(
                    Layout,MenuPlan,ReadablePanel,SafeTextWidth,Y,DrawnMenuRows,true,bTouchHUD);
                const auto Overview=latebrake::ReadResultsOverview(Race,{
                    Mode->GetSelectedEvent(),Mode->IsCareerRace(),Mode->IsPracticeRace(),
                    Mode->IsExperimentalFleetRequested(),Mode->IsProfileReadOnly(),
                    Mode->HasProgressSaveError(),Mode->GetAttemptPreviousBestSeconds(),
                    Mode->GetEventBestSeconds()});
                if (DrawResultsOverview(OverviewLayout,Overview))
                {
                    DrawnMenuRows+=OverviewLayout.ReservedRows;
                    Y=static_cast<float>(OverviewLayout.NextDetailY);
                }
            }
            if (latebrake::IsCareerMenuPage(Mode->GetMenuPage()))
            {
                const auto Cards=latebrake::CalculateCareerEventCardsLayout(
                    Canvas->SizeX,Canvas->SizeY,Layout,MenuPlan,ReadablePanel,
                    SafeTextWidth,Y,DrawnMenuRows,bTouchHUD,Mode->GetMenuPage());
                if (DrawCareerEventCards(Mode,Cards))
                {
                    DrawnMenuRows+=Cards.ReservedRows;
                    Y=static_cast<float>(Cards.NextDetailY);
                }
            }
            if (Mode->GetMenuPage()==latebrake::MenuPage::Profile)
            {
                const auto ProfileLayout=latebrake::CalculateProfileOverviewLayout(
                    Layout,MenuPlan,ReadablePanel,SafeTextWidth,Y,DrawnMenuRows,true,bTouchHUD);
                const auto Profile=latebrake::ReadProfileOverview({
                    Mode->GetCareer().Snapshot(),Mode->GetGarageSnapshot(),
                    Mode->GetCompletedRaceCount(),Mode->GetPersonalBestSeconds(),
                    Mode->GetPersonalBestLapSeconds(),Mode->IsProfileReadOnly(),
                    Mode->HasProgressSaveError()});
                if (DrawProfileOverview(ProfileLayout,Profile))
                {
                    DrawnMenuRows+=ProfileLayout.ReservedRows;
                    Y=static_cast<float>(ProfileLayout.NextDetailY);
                }
            }
        }
        if (!Mode->IsCircuitReadyForGameplay())
        {
            MenuLine(TEXT("TRACK INCOMPLETE - RACE CLOCK AND SCORING DISABLED"), true);
        }
        else if (!Mode->IsRestartPlacementReady())
        {
            MenuLine(TEXT("RESTART GRID NOT VERIFIED - RACE DISABLED"), true);
        }
        else if (!Mode->HasLocalPlayerDriver())
        {
            MenuLine(TEXT("PLAYER CAR NOT READY - RACE CLOCK FROZEN"), true);
        }
        const auto DrawCareerRoadmapDetails=[&]()
        {
            const auto Snapshot=Mode->GetCareer().Snapshot();
            const auto Plan=latebrake::BuildCareerRoadmap(Snapshot,Mode->GetGarageSnapshot(),
                Mode->GetMenuCareerEventId());
            if (!Plan.Valid) return;
            const auto* Event=latebrake::GetCareerEvent(Plan.Target.EventId);
            if (!Event) return;
            const auto& Target=Plan.Target;
            MenuLine(FString::Printf(TEXT("%d LAP(S) | %s | %s"),Event->Laps,
                UTF8_TO_TCHAR(latebrake::CareerRoadmapObjectiveName(Event->Objective)),
                Event->SpawnRival?TEXT("LOCAL RIVAL"):TEXT("SOLO")));
            if (Target.NextMedal!=latebrake::CareerMedal::None)
            {
                const TCHAR* Medal=Target.NextMedal==latebrake::CareerMedal::Bronze?TEXT("BRONZE"):
                    Target.NextMedal==latebrake::CareerMedal::Silver?TEXT("SILVER"):TEXT("GOLD");
                MenuLine(FString::Printf(TEXT("NEXT MEDAL: %s | %.2f %s OR LESS"),Medal,
                    Target.NextMedalTarget,Event->Objective==latebrake::CareerObjective::Clean?
                        TEXT("RECOVERIES"):TEXT("SEC")));
            }
            else MenuLine(TEXT("GOLD MASTERED | REPLAY HAS NO FIRST-MEDAL REWARD"));
            switch (Target.Readiness)
            {
                case latebrake::CareerRoadmapReadiness::Ready:
                    MenuLine(TEXT("PROFILE ELIGIBLE | SELECT TO REQUEST LAUNCH"),true);break;
                case latebrake::CareerRoadmapReadiness::PrerequisiteMissing:
                    if (const auto* Prior=latebrake::GetCareerEvent(Target.MissingPrerequisite))
                        MenuLine(FString::Printf(TEXT("LOCKED | FIRST MEDAL REQUIRED: %s"),
                            UTF8_TO_TCHAR(Prior->Name)),true);
                    break;
                case latebrake::CareerRoadmapReadiness::RequiredCarMissing:
                    MenuLine(TEXT("LOCKED CAR REQUIREMENT | OWN IT BEFORE LAUNCH"),true);break;
                default: break;
            }
            if (Target.RequiredVehicle>=0)
                MenuLine(FString::Printf(TEXT("REQUIRED CAR: %s | UNLOCK ROUTE %d CR | NEED NOW %lld"),
                    UTF8_TO_TCHAR(latebrake::GarageState::Definition(Target.RequiredVehicle).Name),
                    Target.RequiredUnlockCost,static_cast<long long>(Target.CurrentUnlockShortfall)));
            if (Plan.FirstMedalsNeeded>0)
                MenuLine(FString::Printf(TEXT("FIRST-MEDAL ROUTE: %d EVENT(S) | %d LAPS | IF COMPLETED +%d CR"),
                    Plan.FirstMedalsNeeded,Plan.RequiredRaceLaps,Plan.NominalConditionalRewards));
            if (Plan.MinimumAdditionalFunding>0)
                MenuLine(FString::Printf(TEXT("ROUTE NEEDS %lld EXTRA CR BEFORE REQUIRED CAR PURCHASE"),
                    static_cast<long long>(Plan.MinimumAdditionalFunding)));
            if (!bCompact && Plan.StepCount>1)
            {
                MenuLine(TEXT("CONDITIONAL PREREQUISITE ROUTE (NOT AWARDED)"),true);
                for (int I=0;I<Plan.StepCount;++I)
                {
                    const auto& Step=Plan.Steps[static_cast<std::size_t>(I)];
                    const auto* Round=latebrake::GetCareerEvent(Step.EventId);
                    if (!Round) continue;
                    MenuLine(FString::Printf(TEXT("%d. %s | %d laps | conditional +%d CR"),
                        I+1,UTF8_TO_TCHAR(Round->Name),Round->Laps,
                        Step.ConditionalFirstCredits+Step.ConditionalChampionshipBonus));
                }
            }
        };
        const auto DrawCareerCatalogue=[&]()
        {
            const auto& Catalogue=CareerCatalogue.Read(Mode->GetCareer().Snapshot(),
                Mode->GetGarageSnapshot());
            const auto* Section=Catalogue.Section(Mode->GetMenuPage());
            if (!Section) return;
            MenuLine(TEXT("EVENT CATALOGUE | LOCKED EVENTS ARE READ-ONLY"),true);
            MenuLine(FString::Printf(TEXT("%d/%d MEDALS | %d GOLD | %d READY FIRST MEDALS"),
                Section->Completed,Section->Count,Section->Gold,Section->ReadyFirstMedals));
            MenuLine(FString::Printf(TEXT("PROFILE READY %d | LOCKED MEDALS %d | LOCKED CAR %d"),
                Section->Ready,Section->LockedPrerequisite,Section->LockedCar));
            MenuLine(FString::Printf(TEXT("UNCLAIMED FIRST MEDALS %d CR | SERIES BONUS %d CR (CONDITIONAL)"),
                Section->RemainingFirstCredits,Section->RemainingSeriesBonus));
            for (int Index=0;Index<Section->Count;++Index)
            {
                const int Id=Section->RowIds[static_cast<std::size_t>(Index)];
                const auto& Row=Catalogue.Rows[static_cast<std::size_t>(Id)];
                const auto* Event=latebrake::GetCareerEvent(Id);
                if (!Event) continue;
                const bool Selected=Id==Mode->GetMenuCareerEventId();
                const TCHAR* Status=Row.Event.Readiness==latebrake::CareerRoadmapReadiness::PrerequisiteMissing?
                    TEXT("LOCKED"):Row.Event.Readiness==latebrake::CareerRoadmapReadiness::RequiredCarMissing?
                    TEXT("CAR REQUIRED"):Row.Event.Medal==latebrake::CareerMedal::Gold?TEXT("GOLD"):
                    Row.Event.Medal==latebrake::CareerMedal::Silver?TEXT("SILVER"):
                    Row.Event.Medal==latebrake::CareerMedal::Bronze?TEXT("BRONZE"):TEXT("READY");
                MenuLine(FString::Printf(TEXT("%s%02d | %s | %s | %d LAP(S)"),
                    Selected?TEXT("> "):TEXT(""),Id+1,UTF8_TO_TCHAR(Event->Name),Status,Event->Laps),Selected);
                if (Row.Event.Readiness==latebrake::CareerRoadmapReadiness::PrerequisiteMissing)
                {
                    if (const auto* First=latebrake::GetCareerEvent(Row.FirstRouteEvent))
                        MenuLine(FString::Printf(TEXT("  START WITH %s | %d PREREQUISITE MEDAL(S)"),
                            UTF8_TO_TCHAR(First->Name),Row.MissingPrerequisiteMedals));
                    if (!bCompact)
                        MenuLine(FString::Printf(TEXT("  CONDITIONAL ROUTE: %d LAPS | EXTRA %lld CR"),
                            Row.ConditionalRouteLaps,static_cast<long long>(Row.ConditionalAdditionalFunding)));
                }
                if (Row.Event.Readiness==latebrake::CareerRoadmapReadiness::RequiredCarMissing)
                    MenuLine(FString::Printf(TEXT("  OWN %s | UNLOCK COST %d CR | NEED %lld"),
                        UTF8_TO_TCHAR(latebrake::GarageState::Definition(Row.Event.RequiredVehicle).Name),
                        Row.Event.RequiredUnlockCost,static_cast<long long>(Row.Event.CurrentUnlockShortfall)));
            }
        };
        switch (Mode->GetMenuPage())
        {
        case latebrake::MenuPage::Main:
        {
            const auto Focus=Mode->GetMainMenuDashboardSnapshot();
            const auto Destination=latebrake::MainMenuFocusDestination(Focus.Focused);
            if(latebrake::ValidMainMenuDestination(Destination))
                MenuLine(FString::Printf(TEXT("SELECT: OPEN %s"),
                    UTF8_TO_TCHAR(latebrake::MenuPageNames[static_cast<std::size_t>(Destination)])),true);
            MenuLine(bTouchHUD?TEXT("BROWSE: NEXT SECTION | SELECT: OPEN"):
                TEXT("N / PAD RIGHT: NEXT SECTION | ENTER: OPEN"));
            if(!Focus.AllowsNavigation())MenuLine(TEXT("SECTION INPUT UNAVAILABLE"),true);
            MenuLine(TEXT("PAGE UP/DOWN: CYCLE MENU PAGES"));
            break;
        }
        case latebrake::MenuPage::QuickRace:
            if (const auto Practice = latebrake::GetQuickPracticeDefinition(Mode->GetQuickPracticeSelection()); Practice.Valid)
            {
                MenuLine(UTF8_TO_TCHAR(Practice.Name), true);
                MenuLine(Practice.SpawnRival ? TEXT("STANDARD LOCAL RIVAL") : TEXT("NO RIVAL"));
                MenuLine(TEXT("PRACTICE ONLY: no profile credits, medals or PB records."));
                const auto Trial=Mode->GetPendingPracticeTrial();
                MenuLine(Trial.Enabled?TEXT("FREE TRIAL SETUP | NOT SAVED"):
                    TEXT("SAVED GARAGE SETUP | Q ENABLES FREE TRIAL"),true);
                MenuLine(FString::Printf(TEXT("%s | ENGINE %d/3 | GRIP %d/3"),
                    UTF8_TO_TCHAR(latebrake::GarageState::Definition(Trial.Key.Selected).Name),
                    Trial.Key.Engine,Trial.Key.Grip));
                if (Trial.Enabled)
                {
                    MenuLine(Trial.Owned?TEXT("OWNED CAR | TEMPORARY TUNING"):
                        TEXT("UNOWNED CAR | PRACTICE ONLY"));
                    MenuLine(FString::Printf(TEXT("ACCEL %.2fx | GRIP %.2fx | SPEED %.2fx"),
                        Trial.Performance.Acceleration,Trial.Performance.Grip,Trial.Performance.TopSpeed));
                    MenuLine(TEXT("E NEXT CAR | U ENGINE | I GRIP | CTRL+1..6 CAR"));
                    MenuLine(TEXT("Q RETURNS TO SAVED GARAGE; SELECT STARTS PRACTICE."));
                    const auto Plan=Mode->GetPendingPracticeExperimentPlan();
                    if (Plan.Valid)
                    {
                        MenuLine(TEXT("PRACTICE TEST PLAN | SAME MODE & HANDLING"),true);
                        MenuLine(FString::Printf(TEXT("UNTESTED %d | NO FEE-FREE FINISH %d | NEED REPEATS %d"),
                            Plan.Untested,Plan.NoFeeFreeFinish,Plan.NeedsRepeats));
                        MenuLine(FString::Printf(TEXT("COVERAGE %d/%d | %u REPEATS TARGET PER SETUP"),
                            Plan.Sufficient,latebrake::PracticeSetupsPerGroup,
                            latebrake::PracticeRecommendedRepeats));
                        if (Plan.Current.Valid)
                            MenuLine(FString::Printf(TEXT("CURRENT SETUP: %s"),
                                UTF8_TO_TCHAR(latebrake::PracticeExperimentReasonLabel(Plan.Current.Reason))));
                        if (Plan.NextAlternative.Valid)
                        {
                            const auto& Next=Plan.NextAlternative;
                            MenuLine(FString::Printf(TEXT("NEXT TEST: %s E%d/G%d | %s"),
                                UTF8_TO_TCHAR(latebrake::GarageState::Definition(Next.Key.Tuning.Selected).Name),
                                Next.Key.Tuning.Engine,Next.Key.Tuning.Grip,
                                UTF8_TO_TCHAR(latebrake::PracticeExperimentReasonLabel(Next.Reason))));
                            MenuLine(TEXT("LARGE DESKTOP: NEXT TEST STAGES SETUP; SELECT STARTS."));
                        }
                        if (Plan.CoverageComplete())MenuLine(TEXT("SESSION TEST COVERAGE COMPLETE."),true);
                        if (Plan.FastestFeeFree.Valid)
                        {
                            const auto& Best=Plan.FastestFeeFree;
                            MenuLine(FString::Printf(TEXT("MEASURED FEE-FREE BEST: %s E%d/G%d | %.2fs"),
                                UTF8_TO_TCHAR(latebrake::GarageState::Definition(Best.Key.Tuning.Selected).Name),
                                Best.Key.Tuning.Engine,Best.Key.Tuning.Grip,Best.BestFeeFreeFinish));
                        }
                        MenuLine(TEXT("SUGGESTIONS ARE TEST COVERAGE, NOT PREDICTED SPEED."));
                    }
                }
                const auto Preview=Mode->GetPendingPracticeLaunchPreview();
                if (Preview.Valid)
                {
                    MenuLine(FString::Printf(TEXT("NEXT PRACTICE | %d LAPS | %d GATES | %s"),
                        Preview.Laps,Preview.Gates,Preview.Key.Handling==0?
                            TEXT("ARCADE"):TEXT("SIM-INSPIRED")),true);
                    if (!Preview.HasMeasuredFinish)
                        MenuLine(TEXT("NO COMPARABLE FINISH FOR THIS EXACT SETUP"));
                    else
                    {
                        MenuLine(FString::Printf(TEXT("EXACT SETUP | %u FINISHES | BEST %.2fs"),
                            Preview.Record.FinishedAttempts,Preview.Record.BestFinishSeconds));
                        MenuLine(FString::Printf(TEXT("LAST %.2fs | BEST LAP %.2fs"),
                            Preview.Record.LastFinishSeconds,Preview.Record.BestLapSeconds));
                        if (Preview.HasFeeFreeFinish)
                            MenuLine(FString::Printf(TEXT("FEE-FREE BEST %.2fs | %u CLEAN FINISHES"),
                                Preview.Series.FeeFreeFinish.Minimum,Preview.Series.FeeFreeFinishes));
                        if (Preview.HasExactGateReference)
                        {
                            MenuLine(FString::Printf(TEXT("COMPLETE GATE REFERENCE %.2fs"),
                                Preview.GateReferenceSeconds));
                            if (Preview.GateReferenceGapSeconds>0.001)
                                MenuLine(FString::Printf(TEXT("GATE REFERENCE +%.2fs VS SESSION BEST"),
                                    Preview.GateReferenceGapSeconds));
                        }
                        else MenuLine(TEXT("NO COMPLETE GATE REFERENCE YET"));
                    }
                }
            }
            else if (Mode->GetQuickRaceSoloTimeAttackSelection())
            {
                MenuLine(TEXT("MODE: SOLO TIME ATTACK | 1 LAP | NO RIVAL"), true);
                MenuLine(TEXT("The existing single-lap timed event and PB record."));
            }
            else
            {
                MenuLine(TEXT("MODE: CIRCUIT RACE | 3 LAPS | LOCAL RIVAL"), true);
                MenuLine(FString::Printf(TEXT("LOCAL RIVAL: %s (next quick race)"),
                    UTF8_TO_TCHAR(latebrake::RivalDifficultyName(
                        Mode->GetQuickRaceDifficultySelection()))));
            }
            MenuLine(TEXT("BROWSE/N or gamepad Right: ROOKIE / STANDARD / EXPERT / SOLO TIME ATTACK."));
            MenuLine(TEXT("More choices: SOLO PRACTICE 3/5 LAPS | RIVAL PRACTICE 5/10 LAPS."));
            MenuLine(TEXT("Select starts choice. Career uses STANDARD; choices not saved."));
            MenuLine(TEXT("DESKTOP: CLICK A MODE CARD TO SELECT, THEN SELECT TO START."));
            break;
        case latebrake::MenuPage::Career:
            MenuLine(FString::Printf(TEXT("Event: %s"), *Mode->GetCareerEventName()));
            MenuLine(FString::Printf(TEXT("Completed: %d / %d | N browse events"),
                Mode->GetCareer().CompletedCount(), latebrake::CareerEventCount));
            DrawCareerRoadmapDetails();
            MenuLine(TEXT("Select to start; medals unlock following rounds."));
            DrawCareerCatalogue();
            break;
        case latebrake::MenuPage::Championships:
            MenuLine(FString::Printf(TEXT("Rookie Cup: %d/30 pts | Prologue Cup: %d/30 pts"),
                Mode->GetCareer().ChampionshipPoints(0),
                Mode->GetCareer().ChampionshipPoints(1)));
            MenuLine(FString::Printf(TEXT("Selected: %s"), *Mode->GetCareerEventName()));
            DrawCareerRoadmapDetails();
            MenuLine(TEXT("BROWSE/N selects an eligible round; select starts."));
            DrawCareerCatalogue();
            break;
        case latebrake::MenuPage::Challenges:
            MenuLine(TEXT("Clock, clean, precision, consistency, Kestrel, endurance."));
            MenuLine(FString::Printf(TEXT("Selected: %s"), *Mode->GetCareerEventName()));
            DrawCareerRoadmapDetails();
            MenuLine(TEXT("BROWSE/N selects an eligible challenge; select starts."));
            DrawCareerCatalogue();
            break;
        case latebrake::MenuPage::Garage:
        {
            // A complete read-only catalogue of EVERY saved car ID, not
            // just the equipped one. The existing detail pager ensures
            // every row stays accessible on short desktop/Android screens.
            const auto& Catalog=GarageCatalogue.Read(Mode->GetGarageSnapshot());
            MenuLine(FString::Printf(
                TEXT("GARAGE CAR %d/%d | OWNED %d/%d | %d CR"),
                Catalog.SelectedVehicle + 1, latebrake::VehicleCount,
                Catalog.OwnedVehicleCount, latebrake::VehicleCount,
                Catalog.Credits), true);
            // Keep transaction confirmation near the top, even when the
            // catalogue spans multiple paginated detail windows.
            MenuLine(Mode->GetGaragePurchaseDisplayFeedback(), true);
            // A normal Garage page pauses the world, but explicit OS
            // focus loss or standalone manual-pause is a separate gate.
            // Avoid displaying purchasable offers without the suspension
            // warning; this is a read-only view until explicit resume.
            if (Mode->IsFocusLossGuardActive() ||
                Mode->IsManualRacePauseActive())
                MenuLine(TEXT("GARAGE SUSPENDED: RESUME TO EQUIP, BUY OR STYLE"), true);
            if (Mode->IsProfileReadOnly())
                MenuLine(TEXT("NEWER SAVE PROFILE: READ-ONLY, NO PURCHASES"), true);
            // Read-only visual comparison may inspect any locked car. Only
            // the owned car in GarageState can ever be equipped/raced.
            const int32 PreviewId = Mode->GetGaragePreviewVehicleId();
            const auto* PreviewRow = latebrake::FindGarageCatalogEntry(Catalog, PreviewId);
            if (!PreviewRow)
            {
                MenuLine(TEXT("GARAGE PREVIEW UNAVAILABLE: RETURN TO THE GARAGE"), true);
                break;
            }
            const auto& Preview = *PreviewRow;
            MenuLine(FString::Printf(
                TEXT("VIEWING %d/%d: %s | %s"),
                PreviewId + 1, latebrake::VehicleCount,
                UTF8_TO_TCHAR(Preview.Name),
                Preview.Ownership == latebrake::GarageCatalogOwnership::Equipped
                    ? TEXT("EQUIPPED")
                    : Preview.Ownership == latebrake::GarageCatalogOwnership::Owned
                        ? TEXT("OWNED / NOT EQUIPPED")
                        : TEXT("LOCKED / PREVIEW ONLY")), true);
            MenuLine(FString::Printf(
                TEXT("PREVIEW EST.: ACCEL %.2fx | GRIP %.2fx | SPEED %.2fx"),
                Preview.Effective.Acceleration, Preview.Effective.Grip,
                Preview.Effective.TopSpeed));
            // Sequential career unlocks intentionally do not follow the
            // preview cursor. Identify the actual paid target NEXT TO the
            // viewed car so browsing later locked IDs cannot mislead users
            // into thinking Q will buy the pictured prototype.
            if (latebrake::GarageState::IsVehicle(Catalog.NextUnlockId))
            {
                const auto& Next = Catalog.Cars[static_cast<std::size_t>(Catalog.NextUnlockId)];
                MenuLine(FString::Printf(TEXT("Q NEXT: %s | %d CR | NEED %d"),
                    UTF8_TO_TCHAR(Next.Name), Next.UnlockCost, Next.RouteCreditsShort), true);
                MenuLine(TEXT("LOCKED ROWS SHOW TOTAL SEQUENTIAL ROUTE COST."));
            }
            else
            {
                MenuLine(TEXT("ALL CARS OWNED: NO NEXT UNLOCK"), true);
            }
            if (latebrake::GarageState::IsVehicle(Catalog.NextUnlockId) &&
                PreviewId != Catalog.NextUnlockId)
                MenuLine(TEXT("Q UNLOCKS NEXT CAR, NOT THE VIEWED CAR."), true);
            // Q is sequential. Report the whole route to the viewed car,
            // not just its sticker price or today's first unlock.
            // This simulation owns a private snapshot; no real purchase.
            const auto& ViewedPath=UnlockRouteCache.Read(Mode->GetGarageSnapshot(),PreviewId);
            if(ViewedPath.Valid && ViewedPath.Count>0)
            {
                MenuLine(FString::Printf(
                    TEXT("VIEWED UNLOCK ROUTE: %d CAR(S) | %d CR TOTAL | NEED %d"),
                    ViewedPath.Count,ViewedPath.TotalCost,ViewedPath.Shortfall),true);
                MenuLine(UTF8_TO_TCHAR(latebrake::GarageUnlockRouteStateName(ViewedPath.State)),true);
                for(int StepIndex=0;StepIndex<ViewedPath.Count;++StepIndex)
                {
                    const auto& Step=ViewedPath.Steps[static_cast<std::size_t>(StepIndex)];
                    MenuLine(FString::Printf(TEXT("%d. %s | %d CR | TOTAL %d | NEED %d"),
                        StepIndex+1,UTF8_TO_TCHAR(latebrake::GarageState::Definition(Step.Vehicle).Name),
                        Step.Cost,Step.CumulativeCost,Step.CumulativeShortfall),Step.Next);
                }
                if(ViewedPath.Count>1)
                    MenuLine(TEXT("Q BUYS ONE NEXT CAR AT A TIME; TOTAL IS A PREVIEW."));
            }
            MenuLine(TEXT("CLICK 1-6 ABOVE TOP VIEW: DIRECT CAR PREVIEW ONLY"));
            MenuLine(TEXT("F9/F10 or mouse: BROWSE ALL / ENTER: EQUIP IF OWNED"));
            MenuLine(TEXT("PAD: RB FORWARD / B BACK | E EQUIPS NEXT OWNED"));
            MenuLine(FString::Printf(TEXT("ENGINE %d/3 | GRIP %d/3"),
                Catalog.EngineLevel, Catalog.GripLevel));
            // Prices and relative tuning are read-only summaries of the
            // authoritative garage. These messages cannot authorize spending.
            if (!bCompact)
            {
                const auto EngineOffer = latebrake::PreviewGarageUpgrade(
                    Catalog.Credits, Catalog.EngineLevel, latebrake::UpgradeKind::Engine);
                const auto GripOffer = latebrake::PreviewGarageUpgrade(
                    Catalog.Credits, Catalog.GripLevel, latebrake::UpgradeKind::Grip);
                const auto OfferText = [](latebrake::GarageUpgradeOffer offer) -> FString
                {
                    switch (offer.Status)
                    {
                    case latebrake::GarageUpgradeOfferStatus::Affordable:
                        return FString::Printf(TEXT("%d CR READY"), offer.Cost);
                    case latebrake::GarageUpgradeOfferStatus::NeedCredits:
                        return FString::Printf(TEXT("%d CR | NEED %d"),
                            offer.Cost, offer.CreditsShort);
                    case latebrake::GarageUpgradeOfferStatus::Maxed:
                        return TEXT("MAX");
                    default:
                        return TEXT("UNAVAILABLE");
                    }
                };
                MenuLine(FString::Printf(TEXT("NEXT U ENGINE: %s | NEXT I GRIP: %s"),
                    *OfferText(EngineOffer), *OfferText(GripOffer)));
            }
            // Budget advice is cached per exact sanitized garage snapshot.
            // It is descriptive only and never executes a purchase action.
            const auto& Advice=BudgetAdvisor.Read(Mode->GetGarageSnapshot(),PreviewId);
            if (Advice.Valid)
            {
                MenuLine(TEXT("GARAGE BUDGET ADVICE | CONFIGURED MULTIPLIERS ONLY"),true);
                for (const auto& Focus:Advice.Focuses)
                {
                    if (bCompact && Focus.Focus!=latebrake::GarageBudgetFocus::Balanced) continue;
                    const auto& Best=Focus.BestAffordable;
                    const FString Label=UTF8_TO_TCHAR(latebrake::GarageBudgetFocusName(Focus.Focus));
                    if (Best.Valid)
                        MenuLine(FString::Printf(TEXT("%s | %s E%d/G%d | %d CR | %+.1f%% (EST)"),
                            *Label,UTF8_TO_TCHAR(latebrake::GarageState::Definition(Best.Target.VehicleId).Name),
                            Best.Target.EngineLevel,Best.Target.GripLevel,Best.Cost,
                            Focus.AffordableImprovementPercent()));
                    const auto& Next=Focus.NextImprovement;
                    if (!bCompact && Next.Valid)
                        MenuLine(FString::Printf(TEXT("  Next higher %s | %s E%d/G%d | save %lld CR"),
                            *Label,UTF8_TO_TCHAR(latebrake::GarageState::Definition(Next.Target.VehicleId).Name),
                            Next.Target.EngineLevel,Next.Target.GripLevel,
                            static_cast<long long>(Next.CreditsShort)));
                }
                const auto& Viewed=Advice.Focuses[0].BestViewedAffordable;
                if (Viewed.Valid)
                    MenuLine(FString::Printf(TEXT("VIEWED BUDGET BUILD | E%d/G%d | %d CR TOTAL"),
                        Viewed.Target.EngineLevel,Viewed.Target.GripLevel,Viewed.Cost));
                else
                    MenuLine(TEXT("VIEWED CAR HAS NO AFFORDABLE BUILD"));
                MenuLine(TEXT("PLANNING ONLY: Q/U/I CONFIRM INDIVIDUAL PURCHASES"));
            }
            MenuLine(TEXT("ENTER/SELECT: EQUIP VIEWED OWNED CAR | E: NEXT OWNED"));
            MenuLine(TEXT("GARAGE ONLY: Q UNLOCKS | U/I UPGRADES"));
            if (!bTouchHUD)
                MenuLine(TEXT("CTRL+1..6: EQUIP OWNED CARS DIRECTLY (LOCKED CARS CANNOT EQUIP)"));
            MenuLine(TEXT("Q/U/I press twice within 8s to confirm."));
            MenuLine(TEXT("UP/DOWN: MORE GARAGE DETAILS"));
            MenuLine(TEXT("STYLE VIEWED OWNED CAR: F5/F6/F7 | F8 FACTORY (FREE)"), true);
            MenuLine(TEXT("F5 PAINT | F6 STRIPES | F7 RIMS | F8 FACTORY (FREE)"), true);
            MenuLine(TEXT("CTRL+Z UNDO LOOK / CTRL+Y REDO LOOK (SAVED)"));
            MenuLine(TEXT("N / PAD RIGHT: CYCLE CHOOSER TO FULL LOOK PRESETS."));
            if (ShowroomLane.Valid)
            {
                MenuLine(TEXT("MOUSE: PAINT / STRIPE / RIMS OPENS CHOOSER (FREE)."));
                MenuLine(TEXT("N / PAD RIGHT: OPEN OR SWITCH CHOOSER."));
                MenuLine(TEXT("UP/DOWN: FOCUS | ENTER/Y: CHOOSE | M/PAD LEFT: CLOSE."));
            }
            MenuLine(TEXT("PAD: R3 PAINT / L3 STRIPES / LB RIMS"), true);
            if (!Mode->CanCustomizeGarage() &&
                !Mode->IsFocusLossGuardActive() &&
                !Mode->IsManualRacePauseActive() &&
                !Mode->IsProfileReadOnly())
            {
                const bool bLockedPreview =
                    Preview.Ownership == latebrake::GarageCatalogOwnership::LockedAffordable ||
                    Preview.Ownership == latebrake::GarageCatalogOwnership::LockedInsufficientCredits;
                MenuLine(bLockedPreview
                    ? TEXT("CUSTOM LOOK LOCKED: OWN THE VIEWED CAR FIRST")
                    : TEXT("CUSTOM LOOK UNAVAILABLE DURING THIS CAREER RACE"), true);
            }
            // The real paused Pawn now shows the browsed car, not the
            // equipped car. Report source state honestly: this says which
            // engine components are requested, NOT that pixels were QA'd.
            const bool bLiveShowroom = Car->IsGarageShowroomPreviewActive() &&
                Car->GetPresentedGarageVehicleId() == PreviewId;
            MenuLine(FString::Printf(TEXT("LIVE SHOWROOM: %s | %s"),
                bLiveShowroom ? TEXT("VIEWED CAR (VISUAL ONLY)")
                    : TEXT("PREVIEW NOT ACTIVE"),
                Car->IsOriginalVehicleSurfaceCommitted()
                    ? TEXT("SOURCE 3D COMPONENTS")
                    : TEXT("LEGACY CUBE FALLBACK")), true);
            MenuLine(FString::Printf(TEXT("F4 GARAGE ANGLE %d/4 | %s"),
                Car->GetGarageCameraOrbitIndex() + 1,
                Car->IsGarageCameraViewPresented()
                    ? TEXT("SOURCE FRAMED VIEW")
                    : TEXT("NORMAL CAMERA / PREVIEW PENDING")), true);
            const latebrake::GarageLook ViewedLook = Mode->GetGaragePreviewLook();
            MenuLine(FString::Printf(
                TEXT("VIEWED LOOK: %s / %s / %s"),
                UTF8_TO_TCHAR(latebrake::GarageLookChoiceName(
                    latebrake::GarageLookLayer::Paint, ViewedLook.Paint)),
                UTF8_TO_TCHAR(latebrake::GarageLookChoiceName(
                    latebrake::GarageLookLayer::Stripe, ViewedLook.Stripe)),
                UTF8_TO_TCHAR(latebrake::GarageLookChoiceName(
                    latebrake::GarageLookLayer::Wheels, ViewedLook.Wheels))), true);
            const latebrake::GarageLook ActiveLook =
                Mode->GetSelectedGarageLook();
            MenuLine(FString::Printf(
                TEXT("EQUIPPED LOOK: %s / %s / %s"),
                UTF8_TO_TCHAR(latebrake::GarageLookChoiceName(
                    latebrake::GarageLookLayer::Paint, ActiveLook.Paint)),
                UTF8_TO_TCHAR(latebrake::GarageLookChoiceName(
                    latebrake::GarageLookLayer::Stripe, ActiveLook.Stripe)),
                UTF8_TO_TCHAR(latebrake::GarageLookChoiceName(
                    latebrake::GarageLookLayer::Wheels, ActiveLook.Wheels))), true);
            // A shareable reference describes visible cosmetics only; it
            // never grants ownership or makes a saved-look transaction.
            const auto LookCode=latebrake::EncodeGarageLookShareCode(PreviewId,ViewedLook);
            if (LookCode.Valid)
                MenuLine(FString::Printf(
                    TEXT("LOOK REFERENCE: %s | COSMETIC ONLY"),
                    UTF8_TO_TCHAR(LookCode.Text.data())),true);
            // Read-only paint contrast from original sRGB schematic tints.
            // This never examines Unreal tone mapping, lighting or display.
            const auto Legibility=latebrake::EvaluateGaragePaletteLegibility(
                PreviewId,ViewedLook);
            if(latebrake::ValidGaragePaletteLegibility(Legibility))
            {
                MenuLine(FString::Printf(TEXT("SCHEMATIC LOOK: %s"),
                    UTF8_TO_TCHAR(latebrake::GaragePaletteVisibilityLabel(
                        Legibility.Visibility))));
                if(!bCompact)
                    MenuLine(FString::Printf(
                        TEXT("SCHEMATIC STRIPE CONTRAST %.1f:1 | %s"),
                        Legibility.BodyStripeContrast,
                        UTF8_TO_TCHAR(latebrake::GaragePaletteInkLabel(
                            Legibility.Ink))));
                MenuLine(TEXT("NOT A RENDERED CONTRAST AUDIT"));
            }
            MenuLine(TEXT("SIX UE PROTOTYPE CARS / 12-CAR 2D TRIAL IS SEPARATE"), true);
            for (const latebrake::GarageCatalogEntry& Entry : Catalog.Cars)
            {
                // A separate short identity line prevents very long route
                // budgets from pushing EQUIPPED/LOCKED or Q NEXT off-screen.
                FString State;
                const bool bLocked =
                    Entry.Ownership == latebrake::GarageCatalogOwnership::LockedAffordable ||
                    Entry.Ownership == latebrake::GarageCatalogOwnership::LockedInsufficientCredits;
                switch (Entry.Ownership)
                {
                case latebrake::GarageCatalogOwnership::Equipped:
                    State = TEXT("EQUIPPED");
                    break;
                case latebrake::GarageCatalogOwnership::Owned:
                    State = TEXT("OWNED");
                    break;
                case latebrake::GarageCatalogOwnership::LockedAffordable:
                case latebrake::GarageCatalogOwnership::LockedInsufficientCredits:
                    State = TEXT("LOCKED");
                    break;
                }
                // Only the first locked car is actionable with Q. Display
                // that control on the short identity line, not after a long
                // route estimate where the measured HUD clip could hide it.
                const TCHAR* NextFlag = Entry.VehicleId == Catalog.NextUnlockId
                    ? TEXT(" | Q NEXT") : TEXT("");
                const FString SlotLabel = bTouchHUD
                    ? FString::Printf(TEXT("%d."), Entry.VehicleId + 1)
                    : FString::Printf(TEXT("CTRL+%d"), Entry.VehicleId + 1);
                MenuLine(FString::Printf(TEXT("%s %s | %s%s%s"),
                    *SlotLabel, UTF8_TO_TCHAR(Entry.Name), *State, NextFlag,
                    Entry.VehicleId == PreviewId ? TEXT(" | VIEWING") : TEXT("")),
                    Entry.Ownership == latebrake::GarageCatalogOwnership::Equipped ||
                    Entry.VehicleId == PreviewId);
                if (bLocked)
                {
                    if (!Entry.RouteValid)
                    {
                        MenuLine(TEXT("   SEQUENTIAL UNLOCK ROUTE UNAVAILABLE"));
                    }
                    else
                    {
                        // A short companion line keeps the exact total and
                        // missing balance readable on compact touch screens.
                        MenuLine(Entry.RouteBudgetReady
                            ? FString::Printf(TEXT("   ROUTE %d CR | BUDGET READY"),
                                Entry.RouteCost)
                            : FString::Printf(TEXT("   ROUTE %d CR | NEED %d CR"),
                                Entry.RouteCost, Entry.RouteCreditsShort));
                        if (!bCompact)
                        {
                            MenuLine(FString::Printf(
                                TEXT("   VIA %d SEQUENTIAL Q UNLOCK(S)"),
                                Entry.RouteCars));
                        }
                    }
                }
                if (!bCompact)
                {
                    MenuLine(FString::Printf(
                        TEXT("   KIT %s | FACTORY PAINT %s | ACCEL %.2fx | GRIP %.2fx | SPEED %.2fx"),
                        UTF8_TO_TCHAR(
                            latebrake::BodyKitForVehicle(Entry.VehicleId).Name),
                        UTF8_TO_TCHAR(
                            latebrake::PaintForVehicle(Entry.VehicleId).Name),
                        Entry.Effective.Acceleration, Entry.Effective.Grip,
                        Entry.Effective.TopSpeed));
                    const latebrake::GaragePerformanceComparison Comparison =
                        latebrake::CompareGaragePerformance(Catalog, Entry.VehicleId);
                    if (Comparison.Valid)
                    {
                        MenuLine(FString::Printf(
                            TEXT("   VS EQUIPPED: ACC %+.0f%% | GRIP %+.0f%% | SPEED %+.0f%% (EST)"),
                            Comparison.AccelerationPercent, Comparison.GripPercent,
                            Comparison.TopSpeedPercent));
                    }
                }
            }
            break;
        }
        case latebrake::MenuPage::Results:
        {
            const latebrake::QuickRaceRecordReview PB =
                latebrake::ReviewQuickRaceRecord(
                    Mode->GetSelectedEvent(), Mode->IsCareerRace() || Mode->IsPracticeRace() || Mode->IsExperimentalFleetRequested(),
                    latebrake::CanAwardFinishedRace(Race),
                    Mode->HasProgressSaveError(), Race.GetElapsedSeconds(),
                    Mode->GetAttemptPreviousBestSeconds(),
                    Mode->GetEventBestSeconds());
            switch (PB.State)
            {
            case latebrake::QuickRaceRecordState::SaveFailed:
                MenuLine(TEXT("SAVE FAILED: best time and rewards NOT persisted"), true);
                break;
            case latebrake::QuickRaceRecordState::FirstRecord:
                MenuLine(FString::Printf(TEXT("FIRST SAVED PB: %.2fs"),
                    PB.SavedBestSeconds), true);
                break;
            case latebrake::QuickRaceRecordState::Improved:
                MenuLine(FString::Printf(TEXT("NEW SAVED PB: %.2fs | FASTER %.2fs"),
                    PB.SavedBestSeconds, PB.DeltaSeconds), true);
                break;
            case latebrake::QuickRaceRecordState::Matched:
                MenuLine(FString::Printf(TEXT("MATCHED SAVED PB: %.2fs"),
                    PB.SavedBestSeconds));
                break;
            case latebrake::QuickRaceRecordState::Slower:
                MenuLine(FString::Printf(TEXT("SAVED PB: %.2fs | BEHIND +%.2fs"),
                    PB.SavedBestSeconds, PB.DeltaSeconds));
                break;
            default: break; // No fake records for career or invalid results.
            }
            if (!latebrake::CanAwardFinishedRace(Mode->GetRace()))
            {
                MenuLine(TEXT("FINISH NOT RECORDABLE - missing active timing or invalid clock"), true);
            }
            else if (Mode->IsPracticeRace())
            {
                MenuLine(TEXT("PRACTICE COMPLETE | NO SAVED REWARDS OR RECORDS"), true);
                const auto GateReview=Mode->GetPracticeGateReview();
                if (GateReview.Finished && GateReview.NewReference)
                    MenuLine(TEXT("NEW COMPLETE SESSION GATE REFERENCE"),true);
                if (GateReview.Valid && GateReview.Finished)
                {
                    MenuLine(FString::Printf(TEXT("VS PRIOR GATE REFERENCE %.2fs | %d/%d MATCHED GATES"),
                        GateReview.ReferenceFinishSeconds,GateReview.ObservedGates,GateReview.ExpectedGates));
                    MenuLine(FString::Printf(TEXT("SECTORS FASTER %d | SLOWER %d | MATCHED %d"),
                        GateReview.FasterSectors,GateReview.SlowerSectors,GateReview.MatchedSectors));
                    MenuLine(FString::Printf(TEXT("FINAL DELTA %+.2fs | ACTIVE %+.2fs | FEES %+.2fs"),
                        GateReview.Latest.TotalDeltaSeconds,GateReview.Latest.ActiveDeltaSeconds,
                        GateReview.Latest.FeeDeltaSeconds));
                    if (!bCompact && GateReview.LargestLoss.Valid)
                        MenuLine(FString::Printf(TEXT("BIGGEST LOSS L%d G%d: +%.2fs"),
                            GateReview.LargestLoss.Lap,GateReview.LargestLoss.Gate+1,
                            GateReview.LargestLoss.SectorDeltaSeconds));
                    if (!bCompact && GateReview.LargestGain.Valid)
                        MenuLine(FString::Printf(TEXT("BIGGEST GAIN L%d G%d: %.2fs"),
                            GateReview.LargestGain.Lap,GateReview.LargestGain.Gate+1,
                            GateReview.LargestGain.SectorDeltaSeconds));
                    if (!bCompact)
                        for (int I=0;I<GateReview.ObservedGates;++I)
                        {
                            const auto& Gate=GateReview.Rows[static_cast<std::size_t>(I)];
                            if (Gate.Valid)
                                MenuLine(FString::Printf(TEXT("L%d G%d | SECTOR %+.2fs | CUMULATIVE %+.2fs"),
                                    Gate.Lap,Gate.Gate+1,Gate.SectorDeltaSeconds,Gate.TotalDeltaSeconds));
                        }
                }
                else if (GateReview.EvidenceRejected)
                    MenuLine(TEXT("EXACT GATE COMPARISON UNAVAILABLE"));
                const auto Comparison=Mode->GetPracticeComparison();
                using ComparisonStatus=latebrake::PracticeComparisonStatus;
                switch (Comparison.Status)
                {
                case ComparisonStatus::ConfigurationChanged:
                    MenuLine(TEXT("SESSION COMPARISON UNAVAILABLE: CAR/TUNING/HANDLING CHANGED"));break;
                case ComparisonStatus::First:
                    MenuLine(TEXT("FIRST COMPARABLE SESSION ATTEMPT"),true);break;
                case ComparisonStatus::Improved:
                    MenuLine(FString::Printf(TEXT("SESSION BEST IMPROVED BY %.3fs"),
                        -Comparison.DeltaToPreviousBestSeconds),true);break;
                case ComparisonStatus::Matched:
                    MenuLine(TEXT("MATCHED SESSION BEST"));break;
                case ComparisonStatus::Slower:
                    MenuLine(FString::Printf(TEXT("SESSION BEST GAP +%.3fs"),
                        Comparison.DeltaToPreviousBestSeconds));break;
                default:break;
                }
                if (Comparison.Record.FinishedAttempts>0)
                {
                    MenuLine(FString::Printf(TEXT("SESSION ONLY | %u COMPARABLE FINISHES | BEST %.2fs"),
                        Comparison.Record.FinishedAttempts,Comparison.Record.BestFinishSeconds));
                    MenuLine(FString::Printf(TEXT("%s E%d/G%d | %s | SESSION BEST LAP %.2fs"),
                        UTF8_TO_TCHAR(latebrake::GarageState::Definition(Comparison.Configuration.Tuning.Selected).Name),
                        Comparison.Configuration.Tuning.Engine,Comparison.Configuration.Tuning.Grip,
                        Comparison.Configuration.Handling==0?TEXT("ARCADE"):TEXT("SIM-INSPIRED"),
                        Comparison.Record.BestLapSeconds));
                    const auto Series=Mode->GetPracticeAttemptSeries(Comparison.Configuration);
                    if (Series.Valid && Series.Finishes==Comparison.Record.FinishedAttempts)
                    {
                        MenuLine(FString::Printf(TEXT("SESSION MEAN %.2fs | SPREAD %.2fs | SD %.2fs"),
                            Series.Finish.Mean,Series.Finish.Maximum-Series.Finish.Minimum,
                            Series.Finish.PopulationDeviation));
                        MenuLine(FString::Printf(TEXT("FEE-FREE FINISHES %u/%u | LAPS %.0f%%"),
                            Series.FeeFreeFinishes,Series.Finishes,Series.FeeFreeLapPercent()));
                        if (Series.FeeFreeFinishes)
                            MenuLine(FString::Printf(TEXT("BEST FEE-FREE FINISH %.2fs | ATTEMPT %u"),
                                Series.FeeFreeFinish.Minimum,Series.BestFeeFreeFinishAttempt));
                        if (Series.BestFeeFreeLap>0)
                            MenuLine(FString::Printf(TEXT("BEST FEE-FREE LAP %.2fs"),Series.BestFeeFreeLap));
                        if (!bCompact)
                        {
                            MenuLine(FString::Printf(TEXT("MEAN ACTIVE %.2fs | MEAN FEES %.2fs"),
                                Series.Active.Mean,Series.Fees.Mean));
                            MenuLine(TEXT("RECENT MATCHING ATTEMPTS | NEWEST FIRST"),true);
                            for (int I=0;I<Series.RecentCount;++I)
                            {
                                const auto& Attempt=Series.Recent[static_cast<std::size_t>(I)];
                                MenuLine(FString::Printf(TEXT("#%u | %.2fs | FEES %.2fs | BEST LAP %.2fs"),
                                    Attempt.Number,Attempt.Sample.FinishSeconds,
                                    Attempt.Sample.FeeSeconds,Attempt.Sample.BestLapSeconds));
                            }
                        }
                    }
                    if (!bCompact)
                    {
                        const auto Setups=Mode->GetPracticeSetupCatalogue(Comparison.Configuration);
                        if (Setups.Valid)
                        {
                            MenuLine(TEXT("OBSERVED SETUPS | SAME MODE & HANDLING | SESSION ONLY"),true);
                            MenuLine(FString::Printf(TEXT("%d/%d SETUPS TESTED | %d FEE-FREE SETUPS"),
                                Setups.All.Tested,latebrake::PracticeSetupsPerGroup,Setups.All.FeeFreeTested));
                            const auto Ranking=latebrake::RankPracticeSetups(Setups,latebrake::PracticeSetupMetric::BestFinish);
                            for (int I=0;I<FMath::Min(Ranking.Count,3);++I)
                            {
                                const auto& Row=Ranking.Rows[static_cast<std::size_t>(I)];
                                MenuLine(FString::Printf(TEXT("%d. %s E%d/G%d | %.2fs | %u RUNS"),
                                    I+1,UTF8_TO_TCHAR(latebrake::GarageState::Definition(Row.Key.Tuning.Selected).Name),
                                    Row.Key.Tuning.Engine,Row.Key.Tuning.Grip,Row.BestFinish,Row.Finishes));
                            }
                            if (Ranking.SelectedRank>0)
                                MenuLine(FString::Printf(TEXT("CURRENT SETUP LIST POSITION %d/%d"),
                                    Ranking.SelectedRank,Ranking.Count));
                            constexpr latebrake::PracticeSetupAxis Axes[]={
                                latebrake::PracticeSetupAxis::Vehicle,latebrake::PracticeSetupAxis::Engine,
                                latebrake::PracticeSetupAxis::Grip};
                            const TCHAR* Labels[]={TEXT("CAR"),TEXT("ENGINE"),TEXT("GRIP")};
                            for (int I=0;I<3;++I)
                            {
                                const auto Axis=latebrake::ReviewPracticeAxis(Setups,Axes[I],
                                    latebrake::PracticeSetupMetric::BestFinish);
                                if (Axis.FastestAlternative.Valid)
                                {
                                    const auto& Pair=Axis.FastestAlternative;
                                    MenuLine(FString::Printf(TEXT("%s ONLY: %s E%d/G%d | %+.2fs | %d TESTED"),
                                        Labels[I],UTF8_TO_TCHAR(latebrake::GarageState::Definition(
                                            Pair.Candidate.Key.Tuning.Selected).Name),
                                        Pair.Candidate.Key.Tuning.Engine,Pair.Candidate.Key.Tuning.Grip,
                                        Pair.DeltaSeconds,Axis.TestedAlternatives));
                                }
                            }
                            MenuLine(TEXT("OBSERVED TIMES, NOT CONTROLLED PERFORMANCE CLAIMS."));
                        }
                    }
                    if (Comparison.PreviousFinishSeconds>0.0 && !bCompact)
                        MenuLine(FString::Printf(TEXT("VS PREVIOUS COMPARABLE FINISH: %+.3fs"),
                            Comparison.DeltaToPreviousFinishSeconds));
                }
            }
            else
            {
                MenuLine(FString::Printf(TEXT("Last event reward: +%d credits"),
                    Mode->GetLastRaceCredits()));
            }
            // Only the final, timing-eligible Quick Race Circuit checkpoint
            // may snapshot an independently accepted rival route. Never
            // present this as an official rank, winner or credit result.
            switch (Mode->GetLastRivalFinishObservation().State)
            {
            case latebrake::RivalFinishObservationState::RivalRouteAlreadyComplete:
                MenuLine(TEXT("UNOFFICIAL: RIVAL ALREADY CLEARED FINAL GATE"), true);
                break;
            case latebrake::RivalFinishObservationState::RivalStillOnRoute:
                MenuLine(TEXT("UNOFFICIAL: RIVAL ROUTE INCOMPLETE AT FINISH"), true);
                break;
            default: break;
            }
            // This additional result is a sampled post-GO clock margin,
            // not official race placement. Same-frame callbacks are uncertain.
            const latebrake::RivalFinishClockComparison RivalClock =
                Mode->GetLastRivalFinishClockComparison();
            switch (RivalClock.State)
            {
            case latebrake::RivalFinishClockState::RivalEarlierObserved:
                MenuLine(FString::Printf(
                    TEXT("UNOFFICIAL: RIVAL FINAL GATE OBSERVED %.2fs EARLIER"),
                    RivalClock.RivalEarlierSeconds), true);
                break;
            case latebrake::RivalFinishClockState::NearSimultaneousUncertain:
                MenuLine(TEXT("UNOFFICIAL: FINAL GATES TOO CLOSE TO TIME"), true);
                break;
            default: break;
            }
            if (Mode->GetLaunchSpeedMeter().HasSample())
            {
                MenuLine(FString::Printf(
                    TEXT("0-5 km/h launch estimate (session): %.2fs"),
                    Mode->GetLaunchSpeedMeter().SecondsToFiveKmh()));
            }
            const latebrake::FinishedRaceInsights Insights =
                latebrake::BuildFinishedRaceInsights(Mode->GetRace());
            if (Insights.Valid)
            {
                MenuLine(FString::Printf(TEXT("Best timed lap: %.2fs"),
                    Insights.BestLapSeconds));
                if (Insights.HasTheoreticalGap)
                {
                    MenuLine(FString::Printf(
                        TEXT("Gap to best-sectors lap (this run): %.2fs"),
                        Insights.BestToTheoreticalGapSeconds));
                }
                if (Insights.HasLapSpread && !bCompact)
                {
                    MenuLine(FString::Printf(
                        TEXT("Timed lap spread: %.2fs (%d laps)"),
                        Insights.LapSpreadSeconds, Insights.TimedLaps));
                }
                if (Insights.HasLatestVsPrevious && !bCompact)
                {
                    MenuLine(FString::Printf(
                        TEXT("Lap %d vs lap %d: %+.2fs (positive = slower)"),
                        Insights.LatestTimedLapNumber,
                        Insights.PreviousTimedLapNumber,
                        Insights.LatestVsPreviousDeltaSeconds));
                }
            }
            if (Race.GetTimePenaltyCount() > 0)
            {
                MenuLine(FString::Printf(TEXT("Time penalties included: %d (+%.2fs)"),
                    Race.GetTimePenaltyCount(), Race.GetTotalPenaltySeconds()));
                if (Race.GetLastLapPenaltySeconds() > 0.0)
                {
                    MenuLine(FString::Printf(TEXT("Final lap penalties included: +%.2fs"),
                        Race.GetLastLapPenaltySeconds()));
                }
            }
            if (Mode->IsExperimentalFleetRequested())
            {
                MenuLine(TEXT("EXPERIMENTAL FLEET | NO SAVED REWARDS OR RANK"),true);
                const auto Review=Mode->GetFleetRaceReview();
                if (!Review.ValidRoster || !Review.PlayerRouteValid)
                    MenuLine(TEXT("Fleet finish observations unavailable"));
                else
                {
                    MenuLine(FString::Printf(TEXT("Verified routes completed: %d/5 at player finish"),
                        Review.ObservedCompletedRoutes));
                    if (Review.Timing.CohortSector.Valid)
                    {
                        const auto& Sector=Review.Timing.CohortSector;
                        MenuLine(FString::Printf(TEXT("Shared sector G%d: AI gained %d | close %d | lost %d"),
                            Sector.ToOrdinal,Sector.RivalsGained,Sector.RivalsClose,Sector.RivalsLost));
                        if (!bCompact)
                            MenuLine(FString::Printf(TEXT("Sector duration: YOU %.2fs | AI %.2f-%.2fs"),
                                Sector.PlayerSeconds,Sector.MinimumRivalSeconds,Sector.MaximumRivalSeconds));
                    }
                    const auto& Traffic=Review.TrafficHistory;
                    if (Traffic.HasSamples && Traffic.ObservedSeconds>0.0)
                    {
                        MenuLine(FString::Printf(TEXT("Traffic sampled %.1fs | alerts %.1fs | projected paths %.1fs"),
                            Traffic.ObservedSeconds,Traffic.AnyWarningSeconds,Traffic.AnyProjectedSeconds));
                        if (!bCompact && Traffic.Exposure.AccountsFor(Traffic.ObservedSeconds,Traffic.AnyWarningSeconds))
                        {
                            const auto& Exposure=Traffic.Exposure;
                            MenuLine(FString::Printf(TEXT("Multiple sustained rivals %.1fs | alert exposure %.1f car-s"),
                                Exposure.MultiRivalSeconds(),Exposure.ObservedCarWarningSeconds));
                            const auto Direction=Exposure.DominantDirection();
                            if (Direction!=latebrake::FleetTrafficExposureDirection::Count)
                                MenuLine(FString::Printf(TEXT("Main sampled alert direction: %s"),
                                    UTF8_TO_TCHAR(latebrake::TrafficExposureDirectionName(Direction))));
                            if (Exposure.LongestWarning.Valid)
                                MenuLine(FString::Printf(TEXT("Longest sampled alert: AI %d | %.1fs"),
                                    Exposure.LongestWarning.RivalSlot,Exposure.LongestWarning.Duration()));
                            if (Exposure.LongestProjectedPath.Valid)
                                MenuLine(FString::Printf(TEXT("Longest projected-path episode: AI %d | %.1fs"),
                                    Exposure.LongestProjectedPath.RivalSlot,Exposure.LongestProjectedPath.Duration()));
                        }
                        if (Traffic.HasDistance)
                            MenuLine(FString::Printf(TEXT("Closest sampled centres: AI %d | %.1fm | peak alerts %d"),
                                Traffic.NearestObservedSlot,Traffic.MinimumCentreDistanceCm/100.0,
                                Traffic.MaximumConcurrentWarnings));
                    }
                    for(const auto& Row:Review.Rivals)
                    {
                        if (!Row.RouteEvidenceValid)
                        {
                            MenuLine(FString::Printf(TEXT("AI %d | evidence unavailable"),Row.Slot));
                            continue;
                        }
                        FString Status;
                        switch(Row.FinishRelation)
                        {
                        case latebrake::FleetFinishRelation::EarlierObserved:
                            Status=FString::Printf(TEXT("final gate %.2fs earlier (active clock)"),Row.EarlierObservedSeconds);
                            break;
                        case latebrake::FleetFinishRelation::SameClockWindow:
                            Status=TEXT("final gate in uncertain clock window");break;
                        case latebrake::FleetFinishRelation::RouteIncompleteAtPlayerFinish:
                            Status=FString::Printf(TEXT("%d/%d verified gates"),Row.AcceptedGates,
                                Review.RequiredLaps*Review.GateCount);break;
                        default:Status=TEXT("finish comparison unavailable");break;
                        }
                        const auto& Timing=Review.Timing.Rivals[static_cast<std::size_t>(Row.Slot-1)];
                        if (Timing.Availability==latebrake::FleetTimingAvailability::Matched)
                        {
                            if (Timing.Relation==latebrake::FleetTimingRelation::SameClockWindow)
                                Status+=FString::Printf(TEXT(" | G%d close"),Timing.CommonOrdinal);
                            else
                                Status+=FString::Printf(TEXT(" | G%d %+.1fs"),Timing.CommonOrdinal,
                                    Timing.RivalMinusPlayerSeconds);
                        }
                        MenuLine(FString::Printf(TEXT("AI %d | %s | recovery %d/%d verified"),
                            Row.Slot,*Status,Row.SuccessfulRecoveries,Row.RecoveryAttempts));
                    }
                    const auto& Decisions=Review.Decisions;
                    if (Decisions.Valid && Decisions.ObservedRivals>0)
                    {
                        MenuLine(TEXT("AI COMMAND OBSERVATIONS | SAMPLED, NOT PHYSICAL FORCE"),true);
                        if (Decisions.Coverage.Valid)
                        {
                            const auto& Coverage=Decisions.Coverage;
                            MenuLine(FString::Printf(TEXT("Race-window samples: %.1f%% | %d/5 AI with intervals"),
                                100.0*Coverage.Fraction(),Coverage.DurationSlots));
                        }
                        for (const auto& Entry:Decisions.Rivals)
                        {
                            if (!Entry.Valid || !Entry.History.HasDuration()) continue;
                            const auto& H=Entry.History;
                            MenuLine(FString::Printf(TEXT("AI %d | %.1fs sampled | %.0f km/h mean | brake %.1fs"),
                                Entry.Slot,H.ObservedSeconds,H.MeanSpeedKmh(),H.BrakingSeconds));
                            if (!bCompact)
                            {
                                MenuLine(FString::Printf(TEXT("  Queue %.1fs | traffic hold %.1fs | no drive %.1fs"),
                                    H.QueueSeconds,H.TrafficHoldSeconds,H.NoDriveSeconds));
                                if (H.HeadwayQualifiedSeconds>0.0)
                                    MenuLine(FString::Printf(TEXT("  Headway limit %.1fs / %.1fs sampled | release %.1fs"),
                                        H.HeadwayRestrictionSeconds,H.HeadwayQualifiedSeconds,H.HeadwayReleaseSeconds));
                                const auto Context=H.NoDriveContexts.Dominant();
                                if (Context!=latebrake::FleetNoDriveContext::None)
                                    MenuLine(FString::Printf(TEXT("  Main sampled no-drive context: %s"),
                                        UTF8_TO_TCHAR(latebrake::FleetNoDriveContextName(Context))));
                                const auto& Sectors=Entry.Sectors;
                                if (Sectors.Valid && Sectors.ObservedSectors>0)
                                {
                                    MenuLine(FString::Printf(TEXT("  AI sector samples %d/%d | %.1fs gate transitions unassigned"),
                                        Sectors.ObservedSectors,Sectors.SectorCount,Sectors.TransitionSeconds));
                                    if (Sectors.MostNoDriveSector>0)
                                        MenuLine(FString::Printf(TEXT("  Most sampled no-drive: next gate %d | %.1fs of %.1fs observed"),
                                            Sectors.MostNoDriveSector,Sectors.MostNoDrive.NoDriveSeconds,
                                            Sectors.MostNoDrive.ObservedSeconds));
                                    if (Sectors.MostBrakingSector>0)
                                        MenuLine(FString::Printf(TEXT("  Most sampled braking: next gate %d | %.1fs of %.1fs observed"),
                                            Sectors.MostBrakingSector,Sectors.MostBraking.BrakingSeconds,
                                            Sectors.MostBraking.ObservedSeconds));
                                }
                                const auto Stage=H.DominantBrakeOrigin();
                                if (Stage!=latebrake::FleetDecisionStage::Count)
                                    MenuLine(FString::Printf(TEXT("  Main sampled brake origin: %s | longest %.1fs"),
                                        UTF8_TO_TCHAR(latebrake::FleetDecisionStageLabel(Stage)),
                                        H.LongestBrake.Duration()));
                            }
                        }
                    }
                    const auto& Pace=Review.Pace;
                    if (Pace.ValidPlayer && Pace.Player.AllLaps.Valid)
                    {
                        MenuLine(TEXT("OBSERVED ACTIVE-CLOCK PACE | NOT CLEAN LAP RECORDS"),true);
                        const auto& Human=Pace.Player.AllLaps;
                        MenuLine(FString::Printf(TEXT("Your %d laps | best %.2fs | median %.2fs"),
                            Human.Count,Human.BestSeconds,Human.MedianSeconds));
                        if (Human.VariationValid)
                            MenuLine(FString::Printf(TEXT("Mean %.2fs | lap variation %.2fs"),
                                Human.MeanSeconds,Human.DeviationSeconds));
                        if (Pace.Player.AfterLaunch.Valid && !bCompact)
                            MenuLine(FString::Printf(TEXT("After standing-start lap | mean %.2fs"),
                                Pace.Player.AfterLaunch.MeanSeconds));
                        if (Pace.Cohort.Valid)
                            MenuLine(FString::Printf(TEXT("All six | first %d laps | YOU shorter mean %d | AI %d | close %d"),
                                Pace.Cohort.CommonLaps,Pace.Cohort.PlayerShorterMeans,
                                Pace.Cohort.RivalShorterMeans,Pace.Cohort.CloseMeans));
                        for (const auto& Rival:Pace.Rivals)
                        {
                            if (!Rival.EvidenceValid) continue;
                            const auto& Window=Rival.RetainedSectors;
                            if (!bCompact && Window.Valid)
                            {
                                MenuLine(FString::Printf(TEXT("AI %d | retained sectors G%d-%d | YOU shorter %d | AI %d | close %d"),
                                    Rival.Slot,Window.FirstOrdinal,Window.LastOrdinal,Window.PlayerShorter,
                                    Window.RivalShorter,Window.Close));
                                if (Window.LargestPlayerLoss.Valid)
                                {
                                    const auto& Loss=Window.LargestPlayerLoss;
                                    MenuLine(FString::Printf(TEXT("  Retained lap %d gate %d | your duration %.2fs longer"),
                                        Loss.Lap,Loss.Gate,-Loss.RivalMinusPlayerSeconds));
                                }
                            }
                            if (!Rival.CommonLaps.Valid) continue;
                            const auto& Pair=Rival.CommonLaps;
                            MenuLine(FString::Printf(TEXT("AI %d | same %d laps | mean AI-minus-you %+.2fs"),
                                Rival.Slot,Pair.Count,Pair.Difference.Mean));
                            if (!bCompact)
                            {
                                MenuLine(FString::Printf(TEXT("  You shorter %d | AI shorter %d | close %d"),
                                    Pair.PlayerShorter,Pair.RivalShorter,Pair.Close));
                                const auto& Loss=Rival.Sectors.LargestPlayerLoss;
                                if (Rival.Sectors.Valid && Loss.Valid)
                                    MenuLine(FString::Printf(TEXT("  Sector %d | your mean %.2fs longer"),
                                        Loss.Gate,-Loss.RivalMinusPlayerSeconds));
                                else if (!Rival.Sectors.Valid)
                                    MenuLine(TEXT("  Sector averages need equal completed-lap coverage"));
                            }
                        }
                    }
                }
            }
            if (Mode->IsExperimentalFleetRequested())
            {
                const auto Replay=Mode->GetFleetReplayReview();
                const auto Studio=Mode->GetReplayStudioReview();
                if (Studio.valid && latebrake::studio::ValidateReviewSnapshot(Studio))
                {
                    MenuLine(TEXT("REPLAY STUDIO | SOURCE-ONLY REVIEW"),true);
                    MenuLine(FString::Printf(TEXT("%d source frames | %.2fs sampled | %s"),
                        static_cast<int32>(Studio.observedFrames),
                        Studio.sampledSeconds,
                        UTF8_TO_TCHAR(latebrake::studio::ReviewConfidenceName(
                            Studio.confidence))));
                    MenuLine(FString::Printf(TEXT("%d insights | %d practice prompts | no race authority"),
                        static_cast<int32>(Studio.insightCount),
                        static_cast<int32>(Studio.practiceGoalCount)));
                    for (int Slot=0;Slot<(bCompact?2:6);++Slot)
                    {
                        const auto& Car=Studio.cars[static_cast<std::size_t>(Slot)];
                        const FString Driver=Slot==0?FString(TEXT("YOU")):
                            FString::Printf(TEXT("AI %d"),Slot);
                        MenuLine(FString::Printf(TEXT("%s | %.1f km/h mean | %.1fm observed | brake %.0f%%"),
                            *Driver,Car.meanSpeedKmh,Car.distanceMeters,
                            Car.brakeShare*100.0));
                    }
                }
                MenuLine(TEXT("RECENT SIX-CAR REPLAY OBSERVATIONS"),true);
                if (!Replay.Valid)
                    MenuLine(TEXT("No contiguous six-car asphalt sample window available"));
                else
                {
                    const auto& Coverage=Replay.Coverage;
                    MenuLine(FString::Printf(TEXT("Retained %d frames | active %.2f to %.2fs"),
                        static_cast<int32>(Coverage.RetainedFrames),Coverage.FirstClockSeconds,
                        Coverage.LastClockSeconds));
                    MenuLine(FString::Printf(TEXT("Recorded %llu frames | incomplete %llu | segments %llu"),
                        static_cast<unsigned long long>(Coverage.RecordedFrames),
                        static_cast<unsigned long long>(Coverage.IncompleteFrames),
                        static_cast<unsigned long long>(Coverage.Segments)));
                    if (Coverage.EarlierSegmentUsed)
                        MenuLine(TEXT("Earlier contiguous replay window | latest fragment too short"));
                    MenuLine(TEXT("Sampled replay only | no official pass or collision verdict"));
                    MenuLine(TEXT("Wide desktop: replay panel | J/L seek | K play/pause | H next highlight"));
                    if (Replay.HighlightCount==0)
                        MenuLine(TEXT("No qualified highlight in the retained window"));
                    for (unsigned Index=0;Index<Replay.HighlightCount;++Index)
                    {
                        const auto& Highlight=Replay.Highlights[Index];
                        if (!Highlight.Valid) continue;
                        const FString Focus=Highlight.FocusSlot==0?FString(TEXT("YOU")):
                            FString::Printf(TEXT("AI %d"),Highlight.FocusSlot);
                        MenuLine(FString::Printf(TEXT("%.2fs | %s | %s | %.0f km/h"),
                            Highlight.EventSeconds,*Focus,
                            UTF8_TO_TCHAR(latebrake::FleetReplayEventLabel(Highlight.Kind)),
                            Highlight.SampledSpeedKmh));
                    }
                }
            }
            const auto Motion=Mode->GetPlayerSectorMotionReview();
            if (Motion.Valid && Motion.AcceptedGates>0)
            {
                MenuLine(TEXT("SECTOR MOTION REVIEW | ACTUAL SAMPLED CHASSIS"),true);
                MenuLine(FString::Printf(TEXT("Qualified sectors %d/%d | timed %d | missing timing %d"),
                    Motion.QualifiedSectors,Motion.AcceptedGates,Motion.TimedSectors,Motion.MissingTiming));
                for (const auto& Gate:Motion.Gates)
                {
                    if (!Gate.Latest.ValidTiming) continue;
                    const auto& Row=Gate.Latest;
                    MenuLine(FString::Printf(TEXT("G%d L%d | %.2fs active | %.0f%% coverage | %s"),
                        Gate.Gate+1,Row.Lap,Row.ActiveSeconds,100.0*Row.Coverage,
                        UTF8_TO_TCHAR(latebrake::SectorMotionQualityName(Row.Quality))));
                    if (Row.Motion.ObservedSeconds>0.0)
                    {
                        MenuLine(FString::Printf(TEXT("  %.0f km/h mean | %.0f peak | %.1fm sampled path"),
                            Row.Motion.AverageKmh(),Row.Motion.PeakKmh(),Row.Motion.DistanceMeters()));
                        if (!bCompact)
                            MenuLine(FString::Printf(TEXT("  Low speed %.2fs | lateral slip %.2fs | projected off-road %.2fs"),
                                Row.Motion.LowSpeedSeconds,Row.Motion.HighSlipSeconds,Row.Motion.FullOffRoadSeconds));
                    }
                    const auto& Comparison=Gate.LatestComparison;
                    if (Comparison.Valid)
                        MenuLine(FString::Printf(TEXT("  vs L%d: %+.2fs | mean %+.0f km/h | slip %+.2fs"),
                            Comparison.ReferenceLap,Comparison.TimeDeltaSeconds,
                            Comparison.MeanSpeedDeltaKmh,Comparison.SlipDeltaSeconds));
                    else if (Row.StandingStart)
                        MenuLine(TEXT("  Standing start is not compared with rolling sectors"));
                }
            }
            const auto LapMotion=Mode->GetPlayerLapMotionReview();
            if (LapMotion.Valid && LapMotion.Finished && LapMotion.CompletedLaps>0)
            {
                MenuLine(TEXT("FULL LAP MOTION | ACTUAL OBSERVATIONS"),true);
                if (!bTouchHUD && !Mode->IsExperimentalFleetRequested())
                    MenuLine(TEXT("F11: TOGGLE FULL LAP CHART / SECTOR REVIEW"));
                MenuLine(FString::Printf(TEXT("%d/%d QUALIFIED LAPS | %.0f%% OBSERVED CLOCK"),
                    LapMotion.QualifiedLaps,LapMotion.CompletedLaps,100.0*LapMotion.Completed.Coverage()));
                if (LapMotion.Completed.ObservedSeconds>0)
                    MenuLine(FString::Printf(TEXT("SAMPLED PATH %.1fm | MEAN %.0f | PEAK %.0f km/h"),
                        LapMotion.Completed.DistanceMeters(),LapMotion.Completed.MeanKmh(),
                        LapMotion.Completed.PeakKmh()));
                if (LapMotion.BestRolling.Present)
                    MenuLine(FString::Printf(TEXT("BEST QUALIFIED ROLLING LAP L%d %.2fs | %d COMPARABLE"),
                        LapMotion.BestRolling.Lap,LapMotion.BestRolling.Totals.ActiveSeconds,
                        LapMotion.ComparableLaps));
                if (!bCompact)
                {
                    MenuLine(FString::Printf(TEXT("PENALIZED %d | INTERRUPTED %d | LOW COVERAGE %d | UNTIMED %d"),
                        LapMotion.PenalizedLaps,LapMotion.InterruptedLaps,
                        LapMotion.LowCoverageLaps,LapMotion.MissingTimingLaps));
                    for (int Lap=1;Lap<=LapMotion.CompletedLaps;++Lap)
                    {
                        const auto Row=LapMotion.At(Lap);
                        if (!Row.Present)continue;
                        MenuLine(FString::Printf(TEXT("L%d | %.2fs ACTIVE + %.2fs FEE | %.0f%% | %s"),
                            Lap,Row.Totals.ActiveSeconds,Row.Totals.FeeSeconds,
                            100.0*Row.Totals.Coverage(),
                            UTF8_TO_TCHAR(latebrake::LapMotionQualityName(Row.Quality))));
                        if (Row.Totals.ObservedSeconds>0)
                            MenuLine(FString::Printf(TEXT("  %.0f km/h MEAN | %.1fm PATH | %.2fs SLIP"),
                                Row.Totals.MeanKmh(),Row.Totals.DistanceMeters(),Row.Totals.HighSlipSeconds));
                    }
                }
            }
            const auto TrackReview=Mode->GetTrackLimitsReview();
            if (TrackReview.Valid)
            {
                MenuLine(FString::Printf(TEXT("TRACK LIMITS: %d VIOLATIONS | %d CHARGES"),
                    TrackReview.Violations,TrackReview.Penalties),true);
                if (TrackReview.Penalties>0 || TrackReview.RecoveryCount>0)
                {
                    MenuLine(FString::Printf(
                        TEXT("Track fees +%.2fs | recovery fees +%.2fs (included)"),
                        TrackReview.TrackLimitsSeconds,TrackReview.RecoverySeconds));
                }
                if (!bCompact)
                {
                    MenuLine(FString::Printf(
                        TEXT("Warnings %d | rejoins %d | refused charges %d"),
                        TrackReview.Warnings,TrackReview.CleanRejoins,TrackReview.RefusedCharges));
                    for (int32 Index=0;Index<TrackReview.RetainedReceipts;++Index)
                    {
                        const auto Receipt=Mode->GetTrackLimits().Recent(Index);
                        if (Receipt.Event!=latebrake::TrackLimitsEvent::ViolationRecorded &&
                            Receipt.Event!=latebrake::TrackLimitsEvent::PenaltyApplied &&
                            Receipt.Event!=latebrake::TrackLimitsEvent::PenaltyRefused)
                            continue;
                        MenuLine(FString::Printf(
                            TEXT("Lap %d | next gate %d | clock %.2fs | fee +%.2fs"),
                            Receipt.Lap,Receipt.NextGate+1,Receipt.RaceSeconds,
                            Receipt.ActualChargedSeconds));
                    }
                }
            }
            // Review the actual run's latest eight timed laps. Results
            // pagination keeps each row reachable even on small Android
            // viewports, without changing records or reward authority.
            const latebrake::RecentLapReview LapReview =
                latebrake::BuildRecentLapReview(Race);
            if (LapReview.Valid)
            {
                MenuLine(TEXT("RECENT TIMED LAPS (NEWEST FIRST)"), true);
                for (int32 Offset = 0; Offset < LapReview.Count; ++Offset)
                {
                    const auto& Row = LapReview.Rows[Offset];
                    const FString BestLabel = Row.EqualsRunBest
                        ? FString(TEXT("RUN BEST"))
                        : FString::Printf(TEXT("+%.2fs TO BEST"),
                            Row.SecondsBehindRunBest);
                    MenuLine(FString::Printf(
                        TEXT("LAP %d: %.2fs | %s"),
                        Row.CompletedLap, Row.LapSeconds, *BestLabel));
                    if (Row.PenaltyAttributionKnown &&
                        Row.IncludedPenaltySeconds > 0.0)
                    {
                        MenuLine(FString::Printf(
                            TEXT("  FEE +%.2fs INCLUDED | CLOCK EXCL. FEE %.2fs"),
                            Row.IncludedPenaltySeconds,
                            Row.ClockExcludingPenaltySeconds));
                    }
                    if (!bCompact && Row.HasPrevious)
                    {
                        MenuLine(FString::Printf(
                            TEXT("  LAP %d vs prior timed: %+.2fs"),
                            Row.CompletedLap, Row.DeltaToPreviousSeconds));
                        if (Row.HasAdjacentPenaltyComparison &&
                            Row.PenaltyDeltaToPreviousSeconds != 0.0)
                        {
                            MenuLine(FString::Printf(
                                TEXT("  CLOCK EXCL. FEE %+.2fs | FEE CHANGE %+.2fs"),
                                Row.ClockDeltaToPreviousSeconds,
                                Row.PenaltyDeltaToPreviousSeconds));
                        }
                    }
                }
            }
            if (LapReview.Valid && LapReview.CompletePenaltyAttribution)
            {
                MenuLine(FString::Printf(
                    TEXT("%s: %d FEE-FREE / %d PENALIZED LAPS"),
                    LapReview.CoversEntireRace ? TEXT("ALL LAPS") : TEXT("RETAINED LAPS"),
                    LapReview.PenaltyFreeLaps, LapReview.PenalizedLaps));
                if (LapReview.PenalizedLaps > 0)
                {
                    MenuLine(FString::Printf(
                        TEXT("RETAINED FEES +%.2fs | MOST ON LAP %d (+%.2fs)"),
                        LapReview.RetainedPenaltySeconds,
                        LapReview.LargestPenaltyLap,
                        LapReview.LargestPenaltySeconds));
                    MenuLine(TEXT("FEE-EXCLUDED CLOCK IS NOT A LAP RECORD."), true);
                }
            }
            // Compare the final physical lap against a prior, actually
            // completed fee-free reference. Never substitute mixed best splits.
            const auto& Measured = Race.GetMeasuredLapSplits().LastComparison();
            if (latebrake::CanAwardFinishedRace(Race) && Measured.Valid)
            {
                MenuLine(FString::Printf(
                    TEXT("FINAL LAP %d VS FEE-FREE LAP %d: %+.2fs"),
                    Measured.LapNumber, Measured.ReferenceLapNumber,
                    Measured.DeltaSeconds), true);
                MenuLine(FString::Printf(
                    TEXT("GATES FASTER %d | MATCHED %d | SLOWER %d"),
                    Measured.FasterGates, Measured.MatchedGates,
                    Measured.SlowerGates));
                if (Measured.LargestLossGate >= 0)
                    MenuLine(FString::Printf(TEXT("BIGGEST LOSS GATE %d: +%.2fs"),
                        Measured.LargestLossGate+1, Measured.LargestLossSeconds));
                if (Measured.LargestGainGate >= 0)
                    MenuLine(FString::Printf(TEXT("BIGGEST GAIN GATE %d: -%.2fs"),
                        Measured.LargestGainGate+1, Measured.LargestGainSeconds));
                if (!bCompact)
                {
                    for (int32 Index=0; Index<Measured.GateCount; ++Index)
                    {
                        const auto& Row = Measured.Rows[static_cast<std::size_t>(Index)];
                        MenuLine(FString::Printf(
                            TEXT("GATE %d: SPLIT %+.2fs | TOTAL %+.2fs | FEE +%.2fs"),
                            Index+1, Row.SectorDeltaSeconds,
                            Row.CumulativeDeltaSeconds, Row.IncludedFeeSeconds));
                    }
                }
            }
            // Run-local pace distribution. The most recent at most eight
            // genuine timed laps are analyzed; earlier laps may have been
            // evicted and can never be reconstructed from this buffer.
            const latebrake::RecentLapPaceStatistics PaceStatistics =
                latebrake::CalculateRecentLapPaceStatistics(Race);
            if (PaceStatistics.Valid)
            {
                MenuLine(FString::Printf(
                    TEXT("LAST %d TIMED LAPS: %d-%d"),
                    PaceStatistics.SampleCount,
                    PaceStatistics.OldestLap,
                    PaceStatistics.NewestLap), true);
                MenuLine(FString::Printf(
                    TEXT("Recent avg %.2fs | median %.2fs"),
                    PaceStatistics.AverageSeconds,
                    PaceStatistics.MedianSeconds));
                MenuLine(FString::Printf(
                    TEXT("Latest vs recent avg: %+.2fs"),
                    PaceStatistics.NewestVsAverageSeconds));
                if (!bCompact)
                {
                    MenuLine(FString::Printf(
                        TEXT("Recent range %.2f-%.2fs | std dev %.2fs"),
                        PaceStatistics.FastestSampleSeconds,
                        PaceStatistics.SlowestSampleSeconds,
                        PaceStatistics.PopulationDeviationSeconds));
                }
                if (PaceStatistics.ConsecutiveImprovements > 0)
                {
                    MenuLine(FString::Printf(
                        TEXT("Faster in last %d consecutive lap comparisons"),
                        PaceStatistics.ConsecutiveImprovements));
                }
            }

            // Whole-run statistics are independent of the retained eight-lap
            // detail window. Require a timing-qualified physical finish.
            if (latebrake::CanAwardFinishedRace(Race))
            {
                const auto Whole=Race.GetWholeRaceLapSummary();
                if (Whole.Valid && Whole.All.Count>latebrake::RecentTimedLaps::Capacity)
                {
                    MenuLine(FString::Printf(TEXT("FULL RUN: %d LAPS | %d FEE-FREE | %d PENALIZED"),
                        Whole.All.Count,Whole.FeeFree.Count,Whole.Penalized.Count),true);
                    MenuLine(FString::Printf(TEXT("FULL RUN MEAN %.2fs | SPREAD %.2fs | SD %.2fs"),
                        Whole.All.MeanSeconds,Whole.All.SlowestSeconds-Whole.All.FastestSeconds,
                        Whole.All.PopulationDeviationSeconds));
                    MenuLine(FString::Printf(TEXT("FASTEST LAP %d: %.2fs | SLOWEST LAP %d: %.2fs"),
                        Whole.All.FastestLap,Whole.All.FastestSeconds,
                        Whole.All.SlowestLap,Whole.All.SlowestSeconds));
                    if (Whole.FeeFree.Count>0)
                        MenuLine(FString::Printf(TEXT("FULL RUN FEE-FREE BEST LAP %d: %.2fs"),
                            Whole.FeeFree.FastestLap,Whole.FeeFree.FastestSeconds));
                    if (!bCompact)
                    {
                        MenuLine(FString::Printf(TEXT("LONGEST FEE-FREE STREAK %d | FASTER COMPARISONS %d"),
                            Whole.LongestFeeFreeStreak,Whole.LongestImprovementStreak));
                        if (Whole.HasOpeningClosingComparison)
                            MenuLine(FString::Printf(TEXT("FINAL VS OPENING LAP: %+.2fs (MEASURED)"),
                                Whole.ClosingVsOpeningSeconds));
                    }
                }
            }

            // Fee-free physical laps, not adjusted versions of penalized
            // times. Keep the retained-window scope explicit in Results.
            const auto CleanPace = latebrake::BuildCleanLapPaceReview(Race);
            if (CleanPace.Valid)
            {
                MenuLine(FString::Printf(
                    TEXT("FEE-FREE LAPS: %d/%d RETAINED"),
                    CleanPace.CleanLaps, CleanPace.RetainedLaps), true);
                MenuLine(FString::Printf(
                    TEXT("Fastest fee-free lap %d: %.2fs"),
                    CleanPace.FastestLap, CleanPace.FastestSeconds));
                if (CleanPace.HasVariation && !bCompact)
                {
                    MenuLine(FString::Printf(
                        TEXT("Fee-free median %.2fs | median deviation %.2fs"),
                        CleanPace.MedianSeconds,
                        CleanPace.MedianAbsoluteDeviationSeconds));
                }
                if (CleanPace.HasAdjacentComparison && !bCompact)
                {
                    MenuLine(FString::Printf(
                        TEXT("Fee-free lap %d vs %d: %+.2fs"),
                        CleanPace.AdjacentNewerLap, CleanPace.AdjacentOlderLap,
                        CleanPace.AdjacentDeltaSeconds));
                }
            }

            // Best splits come from measured ordered gates and may belong to
            // DIFFERENT laps. Theoretical sum is not an achieved record.
            const latebrake::BestSectorReview SectorReview =
                latebrake::BuildBestSectorReview(Race);
            if (SectorReview.Valid)
            {
                MenuLine(FString::Printf(
                    TEXT("MIXED BEST SECTORS: %.2fs (NOT A TIMED LAP)"),
                    SectorReview.MixedBestSectorsSeconds), true);
                for (int32 Index = 0; Index < SectorReview.Count; ++Index)
                {
                    MenuLine(FString::Printf(
                        TEXT("GATE %d best split %.2fs"),
                        Index + 1, SectorReview.SectorSeconds[Index]));
                }
            }

            // Chassis telemetry is sampled independently from the race
            // clock. Never label speed-integrated distance official.
            if (latebrake::CanAwardFinishedRace(Race))
            {
                const latebrake::SampledDrivingReview DriveReview =
                    latebrake::BuildSampledDrivingReview(
                        Car->GetDrivingStats());
                if (DriveReview.Valid)
                {
                    MenuLine(TEXT("SAMPLED CAR TELEMETRY (ESTIMATED)"), true);
                    MenuLine(FString::Printf(
                        TEXT("%.2fkm speed-est | peak %.0f km/h"),
                        DriveReview.EstimatedDistanceKm,
                        DriveReview.PeakSpeedKmH));
                    MenuLine(FString::Printf(
                        TEXT("Brake %.0f%% sampled | %d applications"),
                        DriveReview.BrakingPercent,
                        DriveReview.BrakeApplications));
                    if (!bCompact)
                    {
                        MenuLine(FString::Printf(
                            TEXT("High lateral slip %.0f%% of sampled time"),
                            DriveReview.HighLateralSlipPercent));
                    }
                    // Optional run-local coaching uses the same accepted physical
                    // samples as the telemetry above. It cannot affect results.
                    const auto Coaching=Car->GetDrivingStats().GetCoachReview();
                    const auto CoachIntegrity=latebrake::VerifyDrivingCoachIntegrity(
                        Car->GetDrivingStats(),Coaching);
                    if (CoachIntegrity.Valid)
                    {
                        const auto CoachDigest=latebrake::BuildDrivingCoachReview(Coaching);
                        const auto CoachGoals=latebrake::BuildDrivingCoachGoals(Coaching);
                        const auto CoachFocus=latebrake::BuildDrivingCoachFocusAreas(Coaching);
                        MenuLine(UTF8_TO_TCHAR(latebrake::DrivingCoachIntegrityLabel(
                            CoachIntegrity.Status)));
                        MenuLine(TEXT("LOCAL DRIVING COACH | OBSERVED CHASSIS ONLY"), true);
                        MenuLine(FString::Printf(
                            TEXT("%.1fs sampled | %llu accepted frames"),
                            Coaching.ObservedSeconds,
                            static_cast<unsigned long long>(Coaching.AcceptedSamples)));
                        MenuLine(UTF8_TO_TCHAR(latebrake::DrivingCoachMessageLabel(
                            Coaching.Message)));
                        if (!bCompact)
                        {
                            MenuLine(FString::Printf(
                                TEXT("Coach: braking %.0f%% | high slip %.0f%%"),
                                100.0*Coaching.BrakeFraction,
                                100.0*Coaching.HighSlipFraction));
                            MenuLine(FString::Printf(
                                TEXT("Observed brake episodes %llu | slip episodes %llu"),
                                static_cast<unsigned long long>(Coaching.AcceptedBrakeEpisodes),
                                static_cast<unsigned long long>(Coaching.AcceptedSlipEpisodes)));
                            if (CoachDigest.Valid &&
                                CoachDigest.Trend!=latebrake::DrivingCoachPaceTrend::Unavailable)
                                MenuLine(UTF8_TO_TCHAR(latebrake::DrivingCoachPaceTrendLabel(
                                    CoachDigest.Trend)));
                            if (CoachDigest.HasLongestBrake)
                                MenuLine(FString::Printf(
                                    TEXT("Longest sampled brake %.2fs"),
                                    CoachDigest.LongestBrake.DurationSeconds));
                            if (CoachGoals.Valid && CoachGoals.Count>0)
                                MenuLine(UTF8_TO_TCHAR(latebrake::DrivingCoachGoalLabel(
                                    CoachGoals.Goals[0].Kind)));
                            if (CoachFocus.Valid && CoachFocus.Count>0)
                            {
                                const auto& Area=CoachFocus.Areas[0];
                                MenuLine(FString::Printf(
                                    TEXT("COACH FOCUS %.1f-%.1fs | %s"),
                                    Area.StartedSeconds,Area.EndedSeconds,
                                    UTF8_TO_TCHAR(latebrake::DrivingCoachFocusLabel(
                                        Area.Kind))));
                            }
                            MenuLine(TEXT("COACH IS ADVISORY: NO TIMING OR CREDIT AUTHORITY"));
                        }
                    }
                    // A real gate must have been accepted by RaceProgress,
                    // and the coach's separate samples must cover its window.
                    const auto Sectors=Mode->GetPlayerCoachSectorReview();
                    if(Sectors.Valid)
                    {
                        MenuLine(TEXT("SAMPLED GATE INTERVALS (NOT OFFICIAL SPLITS)"),true);
                        for(int Index=0;Index<Sectors.GateCount;++Index)
                        {
                            const auto& Sector=Sectors.BestSamples[
                                static_cast<std::size_t>(Index)];
                            if(!Sector.Valid)continue;
                            MenuLine(FString::Printf(
                                TEXT("GATE %d | %.1fs sampled | %.0f km/h | %.0f%% coverage"),
                                Index+1,Sector.ChassisSampleSeconds,
                                Sector.MeanSpeedKmh,100.0*Sector.ChassisCoverageFraction));
                            if(!bCompact)
                                MenuLine(FString::Printf(
                                    TEXT("  SAMPLE BRAKE %.0f%% | SLIP %.0f%% | LAP %d"),
                                    100.0*Sector.BrakingFraction,
                                    100.0*Sector.HighSlipFraction,Sector.LapIndex+1));
                        }
                        const auto Overview=Mode->GetPlayerCoachSectorOverview();
                        if(Overview.Valid && Overview.SuggestedReviewGate>=0)
                        {
                            const int Gate=Overview.SuggestedReviewGate;
                            const auto& Entry=Overview.Gates[
                                static_cast<std::size_t>(Gate)];
                            MenuLine(FString::Printf(TEXT("SAMPLED GATE %d REVIEW: %s"),
                                Gate+1,UTF8_TO_TCHAR(latebrake::CoachSectorAdvisoryFocusLabel(
                                    Entry.Focus))));
                        }
                        if(!bCompact)
                        {
                            const auto Pair=Mode->GetPlayerCoachSectorPairOverview();
                            if(Pair.Valid)
                                for(int Gate=0;Gate<Pair.GateCount;++Gate)
                                {
                                    const auto& Entry=Pair.Gates[
                                        static_cast<std::size_t>(Gate)];
                                    if(!Entry.Valid)continue;
                                    MenuLine(FString::Printf(
                                        TEXT("GATE %d LAP %d VS %d | OBS SPEED %+.1f km/h"),
                                        Gate+1,Entry.NewerLap+1,Entry.EarlierLap+1,
                                        Entry.MeanSpeedKmh.Difference));
                                }
                        }
                        MenuLine(TEXT("SAMPLED GATE INTERVALS DO NOT ALTER RACE RESULTS"));
                    }
                    const auto& Distribution=DriveReview.SpeedDistribution;
                    if (Distribution.Valid)
                    {
                        MenuLine(FString::Printf(
                            TEXT("Average sampled speed %.1f km/h"),
                            Distribution.AverageSpeedKmH));
                        if (!bCompact)
                        {
                            const auto Median=static_cast<std::size_t>(Distribution.MedianBand);
                            const auto P90=static_cast<std::size_t>(Distribution.P90Band);
                            const auto& Edges=latebrake::SampledSpeedEdgesKmH;
                            MenuLine(FString::Printf(
                                TEXT("Time-weighted median %.0f-%.0f | P90 %.0f-%.0f km/h"),
                                Edges[Median],Edges[Median+1],Edges[P90],Edges[P90+1]));
                            for (std::size_t Index=0;Index<Distribution.Rows.size();++Index)
                            {
                                const auto& Row=Distribution.Rows[Index];
                                if (Row.Frames==0) continue;
                                MenuLine(FString::Printf(
                                    TEXT("%.0f-%.0f km/h | %.1fs | %.0f%% of sample"),
                                    Edges[Index],Edges[Index+1],Row.Seconds,
                                    100.0*Row.Seconds/Distribution.TotalSeconds));
                            }
                        }
                    }
                }
            }
            if (latebrake::CanAwardFinishedRace(Race))
            {
                const auto PitSummary = Car->GetPitJournal().Review(
                    Car->GetPitService().StopCount());
                if (PitSummary.Valid)
                {
                    MenuLine(FString::Printf(TEXT("PIT SERVICE | %d COMPLETED"),
                        PitSummary.Count), true);
                    const auto PitFrames=Car->GetPitService().ReviewFrames();
                    if (!bCompact && PitFrames.InterruptedHolds>0)
                        MenuLine(FString::Printf(TEXT("Interrupted holds %llu | longest canceled %.2fs"),
                            static_cast<unsigned long long>(PitFrames.InterruptedHolds),
                            PitFrames.LongestInterruptedHoldSeconds));
                    MenuLine(FString::Printf(
                        TEXT("Damage -%.1f pp | wear -%.1f pp | boost +%.1f pp"),
                        PitSummary.DamageRestored*100.0,
                        PitSummary.WearRemoved*100.0,
                        PitSummary.ChargeRestored*100.0));
                    if (!bCompact)
                    {
                        const auto& Journal=Car->GetPitJournal();
                        for (int32 Index=0; Index<Journal.RetainedCount(); ++Index)
                        {
                            const auto Receipt=Journal.GetRecent(Index);
                            MenuLine(FString::Printf(
                                TEXT("STOP %d | LAP %d | CLOCK %.2fs"),
                                Receipt.Stop, Receipt.Lap, Receipt.RaceSeconds));
                            MenuLine(FString::Printf(
                                TEXT("Damage -%.1f pp | wear -%.1f pp | boost +%.1f pp"),
                                Receipt.DamageRestored*100.0, Receipt.WearRemoved*100.0,
                                Receipt.ChargeRestored*100.0));
                        }
                    }
                }
            }
            // Observational chassis direction mismatch, not tire slip
            // physics, race awards or a saved drifting leaderboard.
            if (latebrake::CanAwardFinishedRace(Race) &&
                Car->GetChassisSlipAngleMeter().GetAcceptedSamples() > 0)
            {
                const latebrake::ChassisSlipAngleMeter& Slip =
                    Car->GetChassisSlipAngleMeter();
                MenuLine(TEXT("CHASSIS SLIP ANGLE (EST, SESSION)"), true);
                MenuLine(FString::Printf(
                    TEXT("PEAK CHASSIS SLIP (EST) %.1f deg | HIGH-ANGLE %.1fs"),
                    Slip.GetPeakAbsoluteDegrees(),
                    Slip.GetHighAngleSeconds()));
            }
            // G peaks are optional per-run world-velocity estimates,
            // never official lap, car performance, award or safety ratings.
            if (latebrake::CanAwardFinishedRace(Race) &&
                Car->GetVehicleGForceMeter().GetAcceptedPairs() > 0)
            {
                const latebrake::VehicleGForceMeter& G =
                    Car->GetVehicleGForceMeter();
                MenuLine(TEXT("CHASSIS G-FORCE ESTIMATES (SESSION)"), true);
                MenuLine(FString::Printf(
                    TEXT("Peak braking %.2fg | peak cornering %.2fg"),
                    G.GetPeakBrakingG(), G.GetPeakCorneringG()));
            }
            // A run-local visual reference, neither a saved all-time
            // leaderboard lap nor a qualifying race classification.
            if (Mode->HasBestLapGhost())
            {
                MenuLine(FString::Printf(
                    TEXT("SESSION GHOST BEACON: %.2fs BEST RECORDED LAP (UNOFFICIAL)"),
                    Mode->GetBestLapGhostSeconds()), true);
            }
            // Unofficial style score from real chassis slip samples;
            // finished-race rewards never consume this value.
            if (latebrake::CanAwardFinishedRace(Race))
            {
                const latebrake::DriftComboMeter& Drift =
                    Car->GetDriftMeter();
                if (Drift.GetComboCount() > 0)
                {
                    MenuLine(TEXT("ARCADE DRIFT SCORE (NO CREDITS)"), true);
                    MenuLine(FString::Printf(
                        TEXT("Drift %.0f pts | combos %d | best %.0f"),
                        Drift.GetTotalPoints(),
                        Drift.GetComboCount(), Drift.GetBestComboPoints()));
                    if (!bCompact)
                    {
                        MenuLine(FString::Printf(
                            TEXT("Qualified slip time %.1fs this run"),
                            Drift.GetTotalDriftSeconds()));
                    }
                }
            }
            MenuLine(TEXT("Select to retry the current event."));
            break;
        }
        case latebrake::MenuPage::Pause:
            MenuLine(TEXT("Select to resume the paused race."));
            break;
        case latebrake::MenuPage::Settings:
        {
            const auto Settings=Mode->GetSettingsMenuSnapshot();
            const auto RaceSize=latebrake::ResolveHudScalePreference(Canvas->SizeX,Canvas->SizeY,
                Settings.HudScale,false,bTouchHUD);
            MenuLine(FString::Printf(TEXT("RACE HUD SIZE: %s | %.0f%% OF AUTO%s"),
                UTF8_TO_TCHAR(latebrake::HudScalePreferenceName(Settings.HudScale)),
                100.0*RaceSize.Layout.Scale/Layout.Scale,
                RaceSize.Limited?TEXT(" | SCREEN LIMIT"):TEXT("")));
            // Pin the chosen setting first in the logical details. Even a
            // compact phone can read the current value before confirming.
            const auto Selected=latebrake::DescribeSettingsControl(Settings,Settings.Selected);
            MenuLine(FString::Printf(TEXT("SELECTED: %s | %s"),
                UTF8_TO_TCHAR(Selected.Title),UTF8_TO_TCHAR(Selected.Value)),true);
            MenuLine(FString::Printf(TEXT("%s"),UTF8_TO_TCHAR(Selected.Status)));
#if PLATFORM_ANDROID
            MenuLine(TEXT("BROWSE: choose setting | SELECT: change"));
#else
            MenuLine(TEXT("N / D-PAD RIGHT: BROWSE | ENTER / Y: CHANGE"));
#endif
            for(const auto Control:latebrake::SettingsControls)
            {
                const auto Desc=latebrake::DescribeSettingsControl(Settings,Control);
                MenuLine(FString::Printf(TEXT("%s%s: %s | %s"),
                    Desc.Selected?TEXT("> "):TEXT(""),
                    UTF8_TO_TCHAR(Desc.Title),UTF8_TO_TCHAR(Desc.Value),
                    UTF8_TO_TCHAR(Desc.ShortStatus)),Desc.Selected);
            }
            MenuLine(FString::Printf(TEXT("HUD DETAIL: %s (SESSION ONLY)"),
                UTF8_TO_TCHAR(latebrake::HudTelemetryModeName(Mode->GetHudTelemetryMode()))),true);
            MenuLine(TEXT("CAMERA EFFECTS: DYNAMIC / REDUCED / FIXED LENS AND LOOK-AHEAD (SESSION)"));
#if !PLATFORM_ANDROID
            MenuLine(TEXT("F2: cycle Focused / Balanced / Detailed"));
            MenuLine(TEXT("F3: TOGGLE DAY/DUSK | NOT SAVED | VISUAL ONLY"));
#endif
        }
#if !UE_BUILD_SHIPPING
            // Real pawn component/material/light-request state. This is a
            // diagnostic of source commands, NOT proof of rendered pixels,
            // physically accurate light or adequate frame rate.
            const auto VisualReport = latebrake::ReportVisualPlaytest(
                true, Car->IsOriginalVehicleSurfaceCommitted(),
                !Car->GetOriginalVehicleTintParameter().IsNone(),
                Car->AreFrontLampsRequestedOn(),
                Mode->IsDuskLightingPreview(),
                Car->GetCommittedOriginalWheelParts());
            MenuLine(FString::Printf(TEXT("LIVE CAR MESH: %s"),
                UTF8_TO_TCHAR(latebrake::VisualPlaytestSurfaceLabel(
                    VisualReport.Surface))),true);
            MenuLine(FString::Printf(TEXT("PAINT PARAM: %s"),
                VisualReport.PaintParameterDiscovered
                    ? *Car->GetOriginalVehicleTintParameter().ToString()
                    : TEXT("NONE / FALLBACK")));
            const int32 FinishCount=Car->GetOriginalVehicleFinishParameterCount();
            MenuLine(FString::Printf(TEXT("FINISH PARAMETERS: %d/5 EXPOSED | %s"),
                FinishCount,FinishCount>0?TEXT("VERIFY SHADER"):TEXT("TINT ONLY")));
            MenuLine(FString::Printf(TEXT("FRONT BEAMS REQUESTED: %s"),
                VisualReport.FrontLampsRequested ? TEXT("ON")
                    : TEXT("OFF (PAUSED OR INACTIVE)")));
            MenuLine(FString::Printf(
                TEXT("3D WHEEL RIG: %d/4 COMPONENTS (NOT PIXELS)"),
                VisualReport.AnimatedWheelPartsCommitted));
            const auto BuildStats=Car->GetOriginalMeshBuildTelemetry();
            MenuLine(FString::Printf(
                TEXT("3D SOURCE BUILDS: %u ATTEMPTS / %u READY"),
                BuildStats.Attempts, BuildStats.Committed));
            const auto CacheStats=Car->GetOriginalRenderCacheStats();
            MenuLine(FString::Printf(
                TEXT("CPU MESH CACHE: %u HIT / %u MISS / %u PREPARED"),
                CacheStats.Hits, CacheStats.Misses, CacheStats.Prepared));
            MenuLine(FString::Printf(
                TEXT("CACHE: %d/%d RESIDENT | %u EVICTIONS | %u FAILED"),
                static_cast<int32>(CacheStats.ResidentEntries),
                static_cast<int32>(latebrake::vehiclemesh::OriginalRenderCacheCapacity),
                CacheStats.Evictions, CacheStats.Failed));
            MenuLine(FString::Printf(
                TEXT("CPU CACHE: %d VERTICES / %d INDICES (NOT VRAM)"),
                static_cast<int32>(CacheStats.ResidentVertices),
                static_cast<int32>(CacheStats.ResidentIndices)));
            const int32 CommittedRim=Car->GetCommittedOriginalRimStyle();
            MenuLine(FString::Printf(TEXT("LIVE 3D RIM: %s"),
                CommittedRim>=0 && CommittedRim<latebrake::GarageWheelOptions
                    ? UTF8_TO_TCHAR(latebrake::GarageLookChoiceName(
                        latebrake::GarageLookLayer::Wheels,CommittedRim))
                    : TEXT("FALLBACK / NO SOURCE MESH")));
            MenuLine(TEXT("SOURCE DIAGNOSTIC ONLY - VERIFY PIXELS IN ENGINE"));
#endif
            break;
        case latebrake::MenuPage::Profile:
            MenuLine(FString::Printf(TEXT("Completed races: %d | Career medals: %d"),
                Mode->GetCompletedRaceCount(), Mode->GetCareer().CompletedCount()));
            MenuLine(FString::Printf(TEXT("Banked credits: %d"),
                Mode->GetTotalCredits()));
            {
                const auto Profile=latebrake::ReadProfileOverview({
                    Mode->GetCareer().Snapshot(),Mode->GetGarageSnapshot(),
                    Mode->GetCompletedRaceCount(),Mode->GetPersonalBestSeconds(),
                    Mode->GetPersonalBestLapSeconds(),Mode->IsProfileReadOnly(),
                    Mode->HasProgressSaveError()});
                MenuLine(UTF8_TO_TCHAR(latebrake::ProfileOverviewStatusLabel(Profile.Status)),true);
                MenuLine(FString::Printf(TEXT("MEDALS: BRONZE %d | SILVER %d | GOLD %d"),
                    Profile.Bronze,Profile.Silver,Profile.Gold));
                MenuLine(FString::Printf(TEXT("CARS %d/%d | EQUIPPED %s"),
                    Profile.OwnedCars,latebrake::VehicleCount,
                    UTF8_TO_TCHAR(latebrake::GarageState::Definition(Profile.EquippedCar).Name)));
                MenuLine(FString::Printf(TEXT("ENGINE %d/3 | GRIP %d/3"),Profile.EngineLevel,Profile.GripLevel));
                if(Profile.CircuitBestValid)
                    MenuLine(FString::Printf(TEXT("CIRCUIT BEST %.2fs"),Profile.CircuitBest));
                if(Profile.BestLapValid)
                    MenuLine(FString::Printf(TEXT("BEST LAP %.2fs"),Profile.BestLap));
            }
            break;
        default: break;
        }
        // Page all generated detail rows in a bounded window instead of
        // silently losing late Results/Career lines. A page transition,
        // resize or changed detail count clamps stale offsets to a valid
        // range. PageUp/PageDown still navigate *menu categories*.
        MenuPager.Synchronize(Mode->GetMenuPage(), MenuDetails.Num(),
            MenuPlan.Valid ? FMath::Max(0, MenuPlan.MaxDetailsRows -
                DrawnMenuRows) : 0);
        const latebrake::MenuDetailWindow DetailWindow = MenuPager.Window();
        if (MenuPlan.Valid)
        {
            for (int32 Index = DetailWindow.Begin;
                 Index < DetailWindow.End; ++Index)
            {
                if (DrawnMenuRows >= MenuPlan.MaxDetailsRows)
                {
                    bMenuOverflow = true;
                    break;
                }
                const auto& Detail = MenuDetails[Index];
                DrawText(Detail.Key, Detail.Value ? Gold : White,
                    X, Y, GEngine->GetSmallFont(), UIScale);
                ++DrawnMenuRows;
                Y += 28.f * UIScale;
            }
            bMenuOverflow = bMenuOverflow ||
                DetailWindow.HasPrevious || DetailWindow.HasNext;
        }
        if (MenuPlan.Valid && bMenuOverflow)
        {
            const FString ClippedNotice = FitHudText(
                DetailWindow.PageCount > 1
                    ? FString::Printf(TEXT("DETAIL PAGE %d/%d | UP/DOWN"),
                        DetailWindow.PageNumber, DetailWindow.PageCount)
                    : FString(TEXT("MORE MENU DETAILS HIDDEN")),
                GEngine->GetSmallFont(), UIScale);
            if (!ClippedNotice.IsEmpty())
            {
                DrawText(ClippedNotice, Gold, X,
                    static_cast<float>(MenuPlan.OverflowNoticeY),
                    GEngine->GetSmallFont(), UIScale);
            }
        }
        // Desktop menu dock: shared enabled/disabled state also gates the
        // actual mouse click dispatcher. Empty, first and last detail
        // pages cannot advertise working scroll arrows.
        if (MouseMenu.Valid)
        {
            const auto MenuAvailability =
                latebrake::AvailableDesktopMenuActions(
                    Mode->GetMenuPage(), MenuPager,
                    Mode->CanEquipGarageViewed());
            float CursorX = 0.f;
            float CursorY = 0.f;
            const bool HasCursor = PlayerOwner->GetMousePosition(
                CursorX, CursorY);
            const latebrake::DesktopMenuMouseAction Hovered = HasCursor
                ? HitTestMenuMouse(CursorX, CursorY)
                : latebrake::DesktopMenuMouseAction::None;
            const auto& FirstButton = MouseMenu.Buttons[0].Bounds;
            DrawText(FString::Printf(TEXT("MENU PAGE %d/%d"),
                static_cast<int32>(Mode->GetMenuPage()),
                static_cast<int32>(latebrake::MenuPageNames.size()) - 1),
                Gold, static_cast<float>(FirstButton.X),
                static_cast<float>(FirstButton.Y - 24.0 * Layout.Scale),
                GEngine->GetSmallFont(), 0.88f * UIScale);
            // A discoverable mouse hint is kept below, not over,
            // the actual clickable rectangles in the right-hand dock.
            const auto& LastButton = MouseMenu.Buttons[5].Bounds;
            DrawText(TEXT("WHEEL: DETAILS"), White,
                static_cast<float>(MouseMenu.Left),
                static_cast<float>(LastButton.Y + LastButton.Height +
                    9.0 * Layout.Scale),
                GEngine->GetSmallFont(), 0.82f * UIScale);
            for (const auto& Button : MouseMenu.Buttons)
            {
                const float BX = static_cast<float>(Button.Bounds.X);
                const float BY = static_cast<float>(Button.Bounds.Y);
                const float BW = static_cast<float>(Button.Bounds.Width);
                const float BH = static_cast<float>(Button.Bounds.Height);
                const bool Enabled =
                    latebrake::DesktopMenuMouseActionEnabled(
                        Button.Action, MenuAvailability);
                const bool Selected = Enabled && Button.Action ==
                    latebrake::DesktopMenuMouseAction::Activate;
                const bool Hover = Enabled && Button.Action == Hovered;
                // Disabled detail controls stay visible, with readable
                // labels but no hover highlight or live hit target.
                const FLinearColor DisabledLabel(0.62f, 0.68f, 0.75f);
                DrawRect(!Enabled
                    ? FLinearColor(0.07f, 0.10f, 0.14f, 0.84f)
                    : Hover
                        ? FLinearColor(0.42f, 0.30f, 0.10f, 0.95f)
                        : (Selected
                            ? FLinearColor(0.27f, 0.20f, 0.09f, 0.9f)
                            : FLinearColor(0.08f, 0.13f, 0.20f, 0.9f)),
                    BX, BY, BW, BH);
                DrawRect(!Enabled ? DisabledLabel :
                    Selected ? Gold : White, BX, BY,
                    3.f * UIScale, BH);
                FString Caption(TEXT("CLOSE"));
                switch (Button.Action)
                {
                case latebrake::DesktopMenuMouseAction::PreviousPage:
                    Caption = TEXT("PREV PAGE"); break;
                case latebrake::DesktopMenuMouseAction::NextPage:
                    Caption = TEXT("NEXT PAGE"); break;
                case latebrake::DesktopMenuMouseAction::DetailsUp:
                    Caption = TEXT("DETAIL UP"); break;
                case latebrake::DesktopMenuMouseAction::DetailsDown:
                    Caption = TEXT("DETAIL DOWN"); break;
                case latebrake::DesktopMenuMouseAction::Activate:
                    Caption = Mode->GetMenuPage() == latebrake::MenuPage::Garage
                        ? FString(UTF8_TO_TCHAR(
                            latebrake::GarageEquipUiCaption(
                                Mode->GetGarageEquipUiState())))
                        : FString(TEXT("SELECT"));
                    break;
                case latebrake::DesktopMenuMouseAction::Close:
                    Caption = TEXT("CLOSE"); break;
                default: break;
                }
                DrawButtonCaption(Caption, FString(), Button.Bounds,
                    !Enabled ? DisabledLabel : Selected ? Gold : White,
                    0.82f * UIScale, 0.0);
            }
            // Only the Garage shows separate clickable cosmetic actions.
            // Uses exactly the same bounded rectangles as mouse hit tests;
            // these buttons do not have economy or race authority.
            if (GarageStyleMenu.Valid)
            {
                const bool bCanEditLook = Mode->CanCustomizeGarage();
                const bool bCanBrowse = Mode->CanBrowseGarage();
                const int32 PreviewVehicle = Mode->GetGaragePreviewVehicleId();
                const latebrake::GarageLook PreviewLook =
                    Mode->GetGaragePreviewLook();
                const latebrake::VehiclePaintRecipe StylePaint =
                    latebrake::PaintForGarageLook(PreviewVehicle, PreviewLook);
                const latebrake::DesktopMenuMouseAction StyleHover =
                    HasCursor ? HitTestMenuMouse(CursorX, CursorY)
                        : latebrake::DesktopMenuMouseAction::None;
                for (const auto& StyleButton : GarageStyleMenu.Buttons)
                {
                    const float BX = static_cast<float>(StyleButton.Bounds.X);
                    const float BY = static_cast<float>(StyleButton.Bounds.Y);
                    const float BW = static_cast<float>(StyleButton.Bounds.Width);
                    const float BH = static_cast<float>(StyleButton.Bounds.Height);
                    const bool bBrowseAction =
                        StyleButton.Action ==
                            latebrake::DesktopMenuMouseAction::GarageBrowsePrevious ||
                        StyleButton.Action ==
                            latebrake::DesktopMenuMouseAction::GarageBrowseNext;
                    const bool Enabled = bBrowseAction
                        ? bCanBrowse : bCanEditLook;
                    const bool Hover = Enabled &&
                        StyleButton.Action == StyleHover;
                    const FLinearColor TextColor = !Enabled
                        ? FLinearColor(0.61f, 0.66f, 0.73f)
                        : Hover ? Gold : White;
                    DrawRect(!Enabled
                        ? FLinearColor(0.07f, 0.10f, 0.14f, 0.84f)
                        : Hover
                            ? FLinearColor(0.42f, 0.30f, 0.10f, 0.95f)
                            : FLinearColor(0.08f, 0.13f, 0.20f, 0.9f),
                        BX, BY, BW, BH);
                    DrawRect(TextColor, BX, BY, 3.f * UIScale, BH);
                    const auto Indicator =
                        latebrake::DescribeGarageStyleButton(
                            StyleButton.Action, PreviewVehicle, PreviewLook);
                    // The 1-based option counter updates immediately on
                    // the viewed car, including an owned parked car.
                    // Factory state is explicit, not another cycle slot.
                    if (!Indicator.Valid) continue;
                    const FString Caption = Indicator.Total > 0
                        ? FString::Printf(TEXT("%s %d/%d"),
                            UTF8_TO_TCHAR(Indicator.Caption),
                            Indicator.Ordinal, Indicator.Total)
                        : FString(UTF8_TO_TCHAR(Indicator.Caption));
                    const bool bPaint = StyleButton.Action ==
                        latebrake::DesktopMenuMouseAction::GaragePaint;
                    const float Swatch = FMath::Clamp(
                        12.f * UIScale, 8.f, 14.f);
                    DrawButtonCaption(Caption, FString(), StyleButton.Bounds,
                        TextColor, 0.82f * UIScale,
                        bPaint ? Swatch + 6.f * UIScale : 0.0);
                    if (bPaint)
                    {
                        // A bounded preview swatch is visual-only: it is
                        // inside the existing hit rectangle, with no new
                        // pointer target, material allocation or input.
                        const auto Rgb = StylePaint.Body;
                        DrawRect(FLinearColor(
                            static_cast<float>(Rgb.R),
                            static_cast<float>(Rgb.G),
                            static_cast<float>(Rgb.B), 1.f),
                            BX + BW - Swatch - 6.f * UIScale,
                            BY + 0.5f * (BH - Swatch),
                            Swatch, Swatch);
                    }
                }

                // Grounded SCREEN-SPACE TOP VIEW of the browsed prototype.
                // It uses the same six vehicle geometry/paint recipes as
                // the source Pawn. Unlike a 3D car actor, this costs no
                // physics, asset loads, capture camera or saved ownership.
                const auto Diagram = latebrake::CalculateGarageSchematic(
                    static_cast<double>(Canvas->SizeX),
                    static_cast<double>(Canvas->SizeY),
                    Layout, GarageStyleMenu, PreviewVehicle, PreviewLook);
                if (Diagram.Valid)
                {
                    const auto& Frame = Diagram.Panel;
                    const float FrameX = static_cast<float>(Frame.X);
                    const float FrameY = static_cast<float>(Frame.Y);
                    const float FrameW = static_cast<float>(Frame.Width);
                    const float FrameH = static_cast<float>(Frame.Height);
                    DrawRect(FLinearColor(0.045f, 0.085f, 0.13f, 0.97f),
                        FrameX, FrameY, FrameW, FrameH);
                    DrawRect(Gold, FrameX, FrameY,
                        FrameW, 2.f * Layout.Scale);
                    // Read-only numbered vehicle selectors in the
                    // reserved 27px title region of the actual diagram.
                    const auto QuickView =
                        latebrake::CalculateGarageQuickViewLayout(Diagram);
                    const auto QuickSnapshot = Mode->GetGarageSnapshot();
                    float PickX=0.f,PickY=0.f;
                    const bool bHasPickCursor=PlayerOwner->GetMousePosition(
                        PickX,PickY);
                    const auto HoverPick=bHasPickCursor
                        ? HitTestMenuMouse(PickX, PickY)
                        : latebrake::DesktopMenuMouseAction::None;
                    if (QuickView.Valid)
                    {
                        for(std::size_t i=0;i<QuickView.Buttons.size();++i)
                        {
                            const auto& Button=QuickView.Buttons[i];
                            const float BX=static_cast<float>(Button.Bounds.X);
                            const float BY=static_cast<float>(Button.Bounds.Y);
                            const float BW=static_cast<float>(Button.Bounds.Width);
                            const float BH=static_cast<float>(Button.Bounds.Height);
                            const bool bViewed=static_cast<int32>(i)==PreviewVehicle;
                            const bool bEquipped=static_cast<int32>(i)==
                                Mode->GetSelectedVehicleId();
                            const bool bOwned=(QuickSnapshot.OwnedVehicleMask &
                                (1 << static_cast<int32>(i))) != 0;
                            const bool bHovered=HoverPick==Button.Action;
                            const FLinearColor Ink=bViewed ? Gold :
                                bEquipped ? FLinearColor(0.21f,0.85f,0.94f) :
                                bOwned ? White : FLinearColor(0.49f,0.55f,0.63f);
                            DrawRect(bViewed
                                ? FLinearColor(0.31f,0.25f,0.09f,1.f)
                                : bHovered
                                    ? FLinearColor(0.19f,0.31f,0.43f,1.f)
                                    : FLinearColor(0.08f,0.13f,0.19f,1.f),
                                BX,BY,BW,BH);
                            DrawRect(Ink,BX,BY,BW,2.f);
                            DrawButtonCaption(FString::FromInt(static_cast<int32>(i)+1),
                                FString(), Button.Bounds, Ink, 0.78f * UIScale, 0.0);
                        }
                    }
                    DrawText(TEXT("CAR TOP VIEW | 2D SCHEMATIC"), Gold,
                        FrameX + 8.f * Layout.Scale,
                        FrameY + FrameH - 14.f * Layout.Scale,
                        GEngine->GetSmallFont(), 0.63f * UIScale);

                    const latebrake::VehiclePaintRecipe Colors =
                        latebrake::PaintForGarageLook(
                            PreviewVehicle, PreviewLook);
                    const auto Convert = [](latebrake::VehiclePaintRgb rgb)
                    {
                        return FLinearColor(
                            static_cast<float>(rgb.R),
                            static_cast<float>(rgb.G),
                            static_cast<float>(rgb.B), 1.f);
                    };
                    // The schematic is deliberately reliable even when a
                    // built-in primitive's Unreal material has no editable
                    // "Color" parameter. Real 3D material QA is separate.
                    for (std::size_t i = 0; i < Diagram.Count; ++i)
                    {
                        const auto& Piece = Diagram.Pieces[i];
                        FLinearColor Ink(0.07f, 0.10f, 0.15f, 0.92f);
                        switch (Piece.Ink)
                        {
                        case latebrake::GarageSchematicInk::Shadow:
                            Ink = FLinearColor(0.f, 0.f, 0.f, 0.45f);
                            break;
                        case latebrake::GarageSchematicInk::Tire:
                            Ink = FLinearColor(0.06f, 0.07f, 0.09f, 1.f);
                            break;
                        case latebrake::GarageSchematicInk::Rim:
                            Ink = Convert(latebrake::RimTintForGarageLook(PreviewLook));
                            break;
                        case latebrake::GarageSchematicInk::Body:
                            Ink = Convert(Colors.Body);
                            break;
                        case latebrake::GarageSchematicInk::Accent:
                            Ink = Convert(Colors.Accent);
                            break;
                        case latebrake::GarageSchematicInk::Canopy:
                            Ink = Convert(Colors.Canopy);
                            break;
                        case latebrake::GarageSchematicInk::Stripe:
                            Ink = Convert(latebrake::StripeTintForGarageLook(PreviewLook));
                            break;
                        default:
                            continue;
                        }
                        DrawRect(Ink,
                            static_cast<float>(Piece.Bounds.X),
                            static_cast<float>(Piece.Bounds.Y),
                            static_cast<float>(Piece.Bounds.Width),
                            static_cast<float>(Piece.Bounds.Height));
                    }
                }
            }
        }

        DrawSettingsPanel(Mode,Layout,MouseMenu,ReadablePanel,bTouchHUD);
        DrawQuickRaceChoicePanel(Mode,Layout,MouseMenu,ReadablePanel,bTouchHUD);
        DrawFleetReplayPanel(Mode,Layout,MouseMenu,ReadablePanel,bTouchHUD);
        if (!DrawLapMotionPanel(Mode,Layout,MouseMenu,ReadablePanel,bTouchHUD))
        {
            if (!DrawPracticeResultsPanel(Mode,Layout,MouseMenu,ReadablePanel,bTouchHUD))
                DrawSectorMotionPanel(Mode,Layout,MouseMenu,ReadablePanel,bTouchHUD);
        }

        // SAVE failures must stay visible even if every optional menu
        // detail row has already been consumed.
        if (MenuPlan.Valid && Mode->HasProgressSaveError())
        {
            const FString SaveNotice = FitHudText(
                bTouchHUD ? TEXT("SAVE FAILED")
                          : TEXT("WARNING: PROGRESS NOT SAVED"),
                GEngine->GetSmallFont(), UIScale);
            if (!SaveNotice.IsEmpty())
            {
                DrawText(SaveNotice, Gold, X,
                    static_cast<float>(MenuPlan.SaveWarningY),
                    GEngine->GetSmallFont(), UIScale);
            }
        }
#if PLATFORM_ANDROID
        const auto Pads = latebrake::CalculateTouchControlLayout(
            Canvas->SizeX, Canvas->SizeY);
        if (Pads.Valid)
        {
            const auto DrawMenuPad = [&](const latebrake::TouchRect& Rect,
                                         const TCHAR* Label)
            {
                DrawRect(FLinearColor(0.15f, 0.23f, 0.32f, 0.65f),
                    static_cast<float>(Rect.X), static_cast<float>(Rect.Y),
                    static_cast<float>(Rect.Width), static_cast<float>(Rect.Height));
                DrawText(FString(Label), Gold, static_cast<float>(Rect.X + 5.0),
                    static_cast<float>(Rect.Y + 4.0),
                    GEngine->GetSmallFont(), UIScale);
            };
            DrawMenuPad(Pads.Restart, TEXT("UP"));
            DrawMenuPad(Pads.Recover, TEXT("DOWN"));
            DrawMenuPad(Pads.CareerNext, TEXT("NEXT"));
            DrawMenuPad(Pads.CareerStart, TEXT("SELECT"));
            DrawMenuPad(Pads.MenuBrowse, TEXT("BROWSE"));
            DrawMenuPad(Pads.Pause, TEXT("CLOSE"));
        }
#endif
        // Menu navigation must not retain an old driving-direction alert.
        WrongWayHint.Reset();
        StuckHint.Reset();
        OffTrackHint.Reset();
        RivalProximityHint.Reset();
        RivalRelativeMotionHint.Reset();
        return;
    }

    // Closing the menu must not retain a previous page's view offset.
    MenuPager.Reset();
    ReplayViewer.Reset();
    SectorViewer.Reset();

    const FLinearColor Primary(0.95f, 0.96f, 1.f, 1.f);
    const FLinearColor Accent(1.f, 0.73f, 0.17f, 1.f);
    const float Scale = static_cast<float>(Layout.Scale);
    const float Left = static_cast<float>(Layout.Left);
    const float Step = static_cast<float>(Layout.LineHeight);
    float Y = static_cast<float>(Layout.Top);
    int32 DrawnTelemetryLines = 0;
    const bool bRaceStatusRunning=Mode->IsCircuitReadyForGameplay() &&
        Mode->IsRestartPlacementReady() && Mode->HasLocalPlayerDriver() &&
        Mode->IsRaceStartGreen() && !Mode->IsFocusLossGuardActive() &&
        !Mode->IsManualRacePauseActive() && !UGameplayStatics::IsGamePaused(this) &&
        (!Mode->IsExperimentalFleetRequested() || Mode->IsExperimentalFleetDriveReady());
    const auto RaceStatusLayout=latebrake::CalculateHudRaceStatusLayout(
        Canvas->SizeX,Canvas->SizeY,Layout,VerticalPlan,HorizontalBounds,SafeTextWidth,
        bTouchHUD,Mode->IsMenuOpen(),Race.IsFinished(),bRaceStatusRunning);
    const auto RaceStatus=latebrake::ReadHudRaceStatus({
        Race.GetCompletedLaps(),Race.GetRequiredLaps(),Race.GetNextCheckpoint(),
        Race.GetCheckpointCount(),Race.GetElapsedSeconds(),Car->GetSpeedKmH(),
        Mode->UsesMilesPerHour(),Race.IsFinished(),bRaceStatusRunning,Car->IsRacePhysicsReady()});
    // Only suppress the original numbers after the complete native panel
    // was successfully drawn with the actual font metrics.
    const bool bRaceStatusDrawn=DrawRaceStatusPanel(RaceStatusLayout,RaceStatus);
    const int32 TelemetryRowLimit=bRaceStatusDrawn?
        RaceStatusLayout.RemainingRows:VerticalPlan.MaxTelemetryLines;
    if (bRaceStatusDrawn) Y=static_cast<float>(RaceStatusLayout.TelemetryTop);

    // Collect bounded candidates before drawing. The later semantic
    // selection protects current alerts from earlier optional rows.
    using latebrake::HudTelemetryKind;
    struct FTelemetryRow
    {
        FString Content;
        FLinearColor Color;
        bool Heading=false;
    };
    TArray<FTelemetryRow> TelemetryRows;
    TelemetryRows.Reserve(latebrake::HudTelemetryCandidateCapacity);
    latebrake::HudTelemetryQueue TelemetryQueue;
    const auto Line = [&](const FString& Content,const FLinearColor& Color,
        bool bHeading=false,HudTelemetryKind Kind=HudTelemetryKind::Analysis)
    {
        if (!VerticalPlan.Valid || Content.IsEmpty() ||
            TelemetryRows.Num()>=latebrake::HudTelemetryCandidateCapacity)
            return;
        const int32 Index=TelemetryRows.Num();
        if(TelemetryQueue.Add(Index,Kind))
            TelemetryRows.Add(FTelemetryRow{Content,Color,bHeading});
    };

    const bool bDriveReviewEligible=Mode->GetHudTelemetryMode()==latebrake::HudTelemetryMode::Detailed &&
        Mode->IsCircuitReadyForGameplay() && Mode->IsRestartPlacementReady() &&
        Mode->HasLocalPlayerDriver() && Mode->IsRaceStartGreen() &&
        !Mode->IsMenuOpen() && !Mode->IsManualRacePauseActive() &&
        !Mode->IsFocusLossGuardActive() && !Mode->GetRace().IsFinished() &&
        !UGameplayStatics::IsGamePaused(this);
    const auto DriveCommandReview=Car->GetDriveCommandReview(
        static_cast<std::uint64_t>(GFrameCounter),Mode->GetCheckpointSessionRevision(),bDriveReviewEligible);
    if(DriveCommandReview.Valid && !DriveCommandPanel.Valid)
    {
        const auto& D=DriveCommandReview.Latest;
        Line(FString::Printf(TEXT("COMMANDS | THR %+.0f%% | STEER %+.0f%%"),
            D.ModeratedThrottle*100.0,D.ModeratedSteering*100.0),
            Primary,false,HudTelemetryKind::Vehicle);
        Line(FString::Printf(TEXT("%s | BRAKE %s | HANDBRAKE %s"),
            UTF8_TO_TCHAR(latebrake::DriveCommandPathName(DriveCommandReview.Path)),
            D.ServiceBrake?TEXT("ON"):TEXT("OFF"),D.Handbrake?TEXT("ON"):TEXT("OFF")),
            Primary,false,HudTelemetryKind::Vehicle);
        Line(FString::Printf(TEXT("COMMAND DIFFERENCE | THR %.0f | STEER %.0f pp (%.1fs)"),
            DriveCommandReview.MeanThrottleModeration*100.0,
            DriveCommandReview.MeanSteeringModeration*100.0,
            DriveCommandReview.ObservedSeconds),Primary,false,HudTelemetryKind::Analysis);
        Line(FString::Printf(TEXT("PEAK COMMAND DIFFERENCE | THR %.0f | STEER %.0f pp"),
            DriveCommandReview.PeakThrottleModeration*100.0,
            DriveCommandReview.PeakSteeringModeration*100.0),
            Primary,false,HudTelemetryKind::Analysis);
    }

    const bool bTimeAttack = Mode->GetSelectedEvent() == latebrake::EventKind::TimeAttack;
    const int32 DisplayLap = FMath::Min(Race.GetCompletedLaps() + 1, Race.GetRequiredLaps());
    const double Elapsed = FMath::Clamp(Race.GetElapsedSeconds(), 0.0, 3599999.0);
    const int32 Minutes = FMath::FloorToInt(Elapsed / 60.0);
    const double Seconds = Elapsed - static_cast<double>(Minutes) * 60.0;

    Line(bCompact ? TEXT("LATEBRAKE") : TEXT("LATEBRAKE  /  RACE BEYOND LIMITS"),
        Accent, true, HudTelemetryKind::Decorative);
    if (!Mode->IsCircuitReadyForGameplay())
    {
        Line(TEXT("TRACK NOT READY - RACE CLOCK AND GATES DISABLED"), Accent, false, HudTelemetryKind::Blocking);
    }
    else if (!Mode->IsRestartPlacementReady())
    {
        Line(bCompact ? TEXT("RESTART FAILED - RACE DISABLED")
                      : TEXT("RESTART GRID NOT VERIFIED - PRESS RESTART AGAIN"),
             Accent, false, HudTelemetryKind::Blocking);
    }
    else if (!Mode->HasLocalPlayerDriver())
    {
        Line(TEXT("PLAYER CAR NOT READY - RACE CLOCK FROZEN"), Accent, false, HudTelemetryKind::Blocking);
    }
    // The focus-loss latch can outlive a failed/OS-controlled world pause.
    // Keep the player informed that racing time remains blocked until an
    // intentional PAUSE/resume, menu exit or restart.
    if (Mode->IsFocusLossGuardActive())
    {
        Line(bCompact ? TEXT("FOCUS LOST - RACE SUSPENDED")
                      : TEXT("APP FOCUS LOST - RACE SUSPENDED; RESUME EXPLICITLY"),
             Accent, false, HudTelemetryKind::Blocking);
    }
    Line(Mode->IsCareerRace()
        ? (bCompact ? FString(TEXT("CAREER RACE"))
                    : FString::Printf(TEXT("CAREER  %s"), *Mode->GetCareerEventName()))
        : (Mode->IsPracticeRace()
            ? FString(UTF8_TO_TCHAR(latebrake::GetQuickPracticeDefinition(Mode->GetActivePractice()).Name))
            : (bTimeAttack ? FString(TEXT("TIME ATTACK"))
                           : FString(TEXT("CIRCUIT RACE")))), Accent, false, HudTelemetryKind::Context);
    if (Mode->IsCareerRace() && !bCompact)
    {
        const int32 Id = Mode->GetActiveCareerEventId();
        const latebrake::CareerEvent* Event = latebrake::GetCareerEvent(Id);
        if (Event && Event->Series >= 0)
        {
            Line(FString::Printf(TEXT("SERIES %d  |  POINTS %d  |  ROUND %d/3"),
                Event->Series + 1, Mode->GetCareer().ChampionshipPoints(Event->Series),
                Event->Round + 1), Primary, false, HudTelemetryKind::Context);
        }
    }
    const FString SpeedLine = Mode->UsesMilesPerHour()
        ? FString::Printf(TEXT("SPEED  %.0f mph"), Car->GetSpeedKmH() * 0.621371f)
        : FString::Printf(TEXT("SPEED  %.0f km/h"), Car->GetSpeedKmH());
    // One existing priority row; no extra line competes with Android controls
    // or authoritative time/checkpoint status on narrow viewports.
    // Keep boost meter in the speed row; compact touch layouts preserve
    // their existing gate/time priority with no new optional overlays.
    // The policy reads actual charge, heat, cooldown and signed forward speed
    // without touching boost physics, checkpoint timing, or player controls.
    // A held key/charged tank alone must never be displayed as immediately
    // usable when the game is paused, finished or track isn't ready.
    const latebrake::NitroHudReadout BoostStatus = latebrake::ReadNitroHud(
        Car->GetNitroBoost(), static_cast<double>(Car->GetForwardSpeedKmH()),
        !Mode->IsMenuOpen() && !Mode->IsManualRacePauseActive() &&
        !UGameplayStatics::IsGamePaused(this) &&
        Mode->IsCircuitReadyForGameplay() && !Race.IsFinished());
    FString BoostStatusText;
    switch (BoostStatus.Phase)
    {
    case latebrake::NitroHudPhase::Active:
        BoostStatusText = TEXT("ACTIVE"); break;
    case latebrake::NitroHudPhase::Cooldown:
        BoostStatusText = FString::Printf(
            TEXT("COOLDOWN %.1fs"), BoostStatus.CooldownSeconds); break;
    case latebrake::NitroHudPhase::Overheated:
        BoostStatusText = TEXT("OVERHEAT"); break;
    case latebrake::NitroHudPhase::Empty:
        BoostStatusText = TEXT("EMPTY"); break;
    case latebrake::NitroHudPhase::BuildSpeed:
        BoostStatusText = TEXT("BUILD SPEED"); break;
    case latebrake::NitroHudPhase::Stored:
        BoostStatusText = TEXT("STORED"); break;
    default:
        BoostStatusText = TEXT("UNAVAILABLE"); break;
    }
    const double RawBoostCharge = Car->GetNitroBoost().ChargeFraction();
    const double DisplayBoostCharge = FMath::IsFinite(RawBoostCharge)
        ? FMath::Clamp(RawBoostCharge, 0.0, 1.0) : 0.0;
    const FString NitroLabel = !bCompact
        ? FString::Printf(TEXT(" | NITRO %s %.0f%%"),
            *BoostStatusText, DisplayBoostCharge * 100.0)
        : FString();
    if (!bRaceStatusDrawn)
        Line((Car->IsHandbrakeHeld() && !bCompact
            ? SpeedLine + TEXT(" | HANDBRAKE") : SpeedLine) + NitroLabel, Primary, false, HudTelemetryKind::Speed);
    else
    {
        // Speed moved to its own tile; preserve the original auxiliary
        // nitro observation and make a held handbrake explicitly visible.
        if (Car->IsHandbrakeHeld())
            Line(TEXT("HANDBRAKE HELD"),Accent,false,HudTelemetryKind::Urgent);
        Line(FString::Printf(TEXT("NITRO %s %.0f%%"),*BoostStatusText,
            DisplayBoostCharge*100.0),Primary,false,HudTelemetryKind::Vehicle);
    }

    // Always prioritize authoritative lap/next gate and race clock above
    // optional proximity, wayfinding and driving telemetry on small phones.
    if (!bRaceStatusDrawn)
    {
        Line(bTouchHUD
            ? FString::Printf(TEXT("L%d/%d G%d/%d"),
                DisplayLap, Race.GetRequiredLaps(),
                Race.GetNextCheckpoint() + 1, Race.GetCheckpointCount())
            : FString::Printf(TEXT("LAP  %d / %d  |  GATE  %d / %d"),
                DisplayLap, Race.GetRequiredLaps(),
                Race.GetNextCheckpoint() + 1, Race.GetCheckpointCount()), Primary, false, HudTelemetryKind::Progress);
        Line(FString::Printf(TEXT("TIME  %02d:%05.2f"), Minutes, Seconds), Accent, true, HudTelemetryKind::Clock);
    }
    // Optional, clearly ESTIMATED automatic gearbox telemetry on desktop.
    // Preserve gate/time rows and mobile touch controls as first priority.
    if (!bCompact && !bTouchHUD &&
        VerticalPlan.MaxTelemetryLines >= 24)
    {
        const latebrake::AutomaticTransmissionState Gear =
            Car->GetTransmissionReadout();
        if (Gear.Valid)
        {
            const FString GearLabel = Gear.Gear < 0
                ? FString(TEXT("R"))
                : FString::Printf(TEXT("%d"), Gear.Gear);
            Line(FString::Printf(
                TEXT("AUTO GEAR %s | RPM EST %d%s"),
                *GearLabel, Gear.EstimatedRpm,
                Gear.Shifting ? TEXT(" | SHIFT") : TEXT("")),
                Gear.Shifting ? Accent : Primary, false, HudTelemetryKind::Vehicle);
        }
    }
    // Saved solo PB is a deadline for official elapsed clock, not predicted
    // finish. No new touch HUD row may compete with steering/gate controls.
    if (!bCompact && !bTouchHUD)
    {
        const bool bRunning =
            Mode->IsCircuitReadyForGameplay() &&
            Mode->IsRestartPlacementReady() &&
            Mode->HasLocalPlayerDriver() && Mode->IsRaceStartGreen() &&
            !Mode->IsMenuOpen() && !Mode->IsFocusLossGuardActive() &&
            !Mode->IsManualRacePauseActive() &&
            !UGameplayStatics::IsGamePaused(this);
        const latebrake::TimeAttackPersonalBestTarget PbTarget =
            latebrake::MeasureTimeAttackPersonalBestTarget(
                Mode->GetSelectedEvent(), Mode->IsCareerRace() || Mode->IsPracticeRace(), bRunning,
                Race.IsFinished(), Race.GetElapsedSeconds(),
                Mode->GetEventBestSeconds());
        if (PbTarget.Valid)
        {
            Line(PbTarget.DeadlineReached
                ? FString::Printf(TEXT("PB CLOCK OVER  +%.2fs  |  TARGET %.2fs"),
                    PbTarget.SecondsOver, PbTarget.SavedBestSeconds)
                : FString::Printf(TEXT("PB CLOCK  %.2fs LEFT  |  TARGET %.2fs"),
                    PbTarget.SecondsRemaining, PbTarget.SavedBestSeconds),
                Accent, false, HudTelemetryKind::Pace);
        }
    }
    // Help a human recover from a possible obstacle deadlock: four seconds
    // of qualified forward throttle with almost no physical movement.
    // A separate read-only observation NEVER recovers or charges the car.
    // The real R/RECOVER action still enforces its placement/penalty rules.
    if (LastWayfindingPawn.Get() != Car ||
        LastWayfindingSession != Mode->GetCheckpointSessionRevision() ||
        LastWayfindingTeleport != Car->GetTeleportRevision())
    {
        StuckHint.Reset();
    }
    const FVector RecoveryHintPosition = Car->GetActorLocation();
    const bool bRecoveryHintEligible =
        Mode->IsCircuitReadyForGameplay() &&
        Mode->IsRestartPlacementReady() &&
        Mode->HasLocalPlayerDriver() && Mode->IsRaceStartGreen() &&
        Car->IsRacePhysicsReady() && !Race.IsFinished() &&
        !Mode->IsFocusLossGuardActive() && !Mode->IsManualRacePauseActive() &&
        !UGameplayStatics::IsGamePaused(this);
    const bool bPossiblyStuck = StuckHint.Observe({
        static_cast<double>(GetWorld()->GetDeltaSeconds()),
        static_cast<double>(RecoveryHintPosition.X),
        static_cast<double>(RecoveryHintPosition.Y),
        static_cast<double>(Car->GetSpeedKmH()) / 0.036,
        Car->IsAttemptingForwardDrive(), bRecoveryHintEligible});
    const auto RecoveryNotice=bRecoveryHintEligible
        ? Mode->GetRecoveryNotice() : latebrake::PlayerRecoveryNotice::None;
    switch (RecoveryNotice)
    {
    case latebrake::PlayerRecoveryNotice::Occupied:
        Line(TEXT("RECOVER BLOCKED: RIVAL AT LANDING | NO FEE"), Accent, false, HudTelemetryKind::Urgent);
        break;
    case latebrake::PlayerRecoveryNotice::TrafficUnavailable:
        Line(TEXT("RECOVER BLOCKED: TRAFFIC UNKNOWN | NO FEE"), Accent, false, HudTelemetryKind::Urgent);
        break;
    case latebrake::PlayerRecoveryNotice::LandingUnavailable:
        Line(TEXT("RECOVER BLOCKED: LANDING UNAVAILABLE | NO FEE"), Accent, false, HudTelemetryKind::Urgent);
        break;
    case latebrake::PlayerRecoveryNotice::FeeUnavailable:
        Line(TEXT("RECOVER BLOCKED: CLOCK UNAVAILABLE | NO FEE"), Accent, false, HudTelemetryKind::Urgent);
        break;
    case latebrake::PlayerRecoveryNotice::PlacementUnverified:
        Line(TEXT("RECOVER FAILED: PLACEMENT UNVERIFIED | NO FEE"), Accent, false, HudTelemetryKind::Urgent);
        break;
    case latebrake::PlayerRecoveryNotice::VerifiedAndCharged:
        Line(TEXT("RECOVER VERIFIED | +5s INCLUDED IN TIME"), Primary, false, HudTelemetryKind::Urgent);
        break;
    default:
        if (bPossiblyStuck)
        {
            Line(bTouchHUD ? TEXT("NO MOTION? TAP RECOVER (+5s)")
                           : TEXT("NO MOTION? PRESS R TO RECOVER (+5s)"), Accent, false, HudTelemetryKind::Urgent);
        }
        break;
    }
    // A genuinely guarded race-start sequence. Countdowns take a bounded
    // priority row only when track, physical player and grid are ready.
    // The authoritative clock / gate / physics / rival policies all use
    // this same GameMode start light (not an independent HUD timer).
    if (Mode->IsExperimentalFleetRequested() && !Mode->IsFleetStartPresentationReady() &&
        !Race.IsFinished())
    {
        const auto Fleet=Mode->GetFleetAttemptReadout();
        const auto Startup=Mode->GetFleetStartupReadout();
        if (Fleet.Phase==latebrake::FleetAttemptPhase::Faulted)
            Line(FString::Printf(TEXT("FLEET: %s | RESTART"),
                UTF8_TO_TCHAR(latebrake::FleetAttemptFaultName(Fleet.Fault))),Accent,true, HudTelemetryKind::Start);
        else if (Fleet.Phase!=latebrake::FleetAttemptPhase::Running)
        {
            const char* Detail=Startup.Cause==latebrake::FleetStartupCause::UnsafeGrid
                ? latebrake::FleetGridFailureName(Startup.Grid.Failure)
                : latebrake::FleetStartupCauseName(Startup.Cause);
            if (Startup.Phase==latebrake::FleetStartupPhase::Settling)
                Detail="verifying settled grid";
            Line(FString::Printf(TEXT("GRID: %s | %.0fs left"),
                UTF8_TO_TCHAR(Detail),Startup.RemainingSeconds),Accent,true, HudTelemetryKind::Start);
            if (Startup.Grid.Slot>=0 && Startup.Cause==latebrake::FleetStartupCause::UnsafeGrid)
                Line(FString::Printf(TEXT("Check grid slot %d"),Startup.Grid.Slot+1),Primary, false, HudTelemetryKind::Start);
        }
        else Line(TEXT("FLEET DRIVE SUSPENDED"),Accent,true, HudTelemetryKind::Start);
    }
    else if (Mode->IsCircuitReadyForGameplay() &&
        Mode->HasLocalPlayerDriver() && Mode->IsRestartPlacementReady())
    {
        switch (Mode->GetRaceStartPhase())
        {
        case latebrake::RaceStartPhase::Three:
            Line(TEXT("START LIGHTS  3"), Accent, true, HudTelemetryKind::Start);
            break;
        case latebrake::RaceStartPhase::Two:
            Line(TEXT("START LIGHTS  2"), Accent, true, HudTelemetryKind::Start);
            break;
        case latebrake::RaceStartPhase::One:
            Line(TEXT("START LIGHTS  1"), Accent, true, HudTelemetryKind::Start);
            break;
        case latebrake::RaceStartPhase::Go:
            Line(TEXT("GO!"), Accent, true, HudTelemetryKind::Start);
            break;
        default:
            break;
        }
    }
    // Approximate physics sampling only. Never affects official race time,
    // awards or saved progression and never displaces compact phone rows.
    if (!bCompact && Mode->GetLaunchSpeedMeter().HasSample() &&
        Race.GetElapsedSeconds() <= 15.0)
    {
        Line(FString::Printf(TEXT("LAUNCH 0-5 km/h  %.2fs EST"),
            Mode->GetLaunchSpeedMeter().SecondsToFiveKmh()), Primary);
    }
    // Show only after a completed, valid sampled lap. A small non-colliding
    // 3D reference beacon follows the best *this attempt*, not profile data.
    if (!bCompact && Mode->HasBestLapGhost() &&
        Race.GetCompletedLaps() > 0 && !Race.IsFinished() &&
        Mode->IsRaceStartGreen() && Mode->HasLocalPlayerDriver())
    {
        if (Mode->IsBestLapGhostDisplayEnabled())
        {
            Line(FString::Printf(
                TEXT("BEST-LAP GHOST %.2fs | G HIDE (RUN ONLY)"),
                Mode->GetBestLapGhostSeconds()), Primary);
        }
        else
        {
            Line(TEXT("BEST-LAP GHOST HIDDEN | G SHOW (RUN ONLY)"), Primary);
        }
    }
    // Purely geometric 3D distance at the SAME lap clock, not a race
    // position/pace delta. Hidden/paused ghosts and compact mobile layouts
    // never add this optional telemetry row.
    if (!bCompact)
    {
        double GhostDistanceMeters = 0.0;
        if (Mode->TryGetBestLapGhostSeparationMeters(GhostDistanceMeters))
        {
            if (Mode->UsesMilesPerHour())
            {
                Line(FString::Printf(
                    TEXT("GHOST DIST  %.0f ft (SAME LAP TIME)"),
                    GhostDistanceMeters * 3.280839895), Primary);
            }
            else
            {
                Line(FString::Printf(
                    TEXT("GHOST DIST  %.0f m (SAME LAP TIME)"),
                    GhostDistanceMeters), Primary);
            }
        }
    }
    // Keyboard/gamepad camera choice is advisory. Place after official
    // lap/time readouts, and reserve scarce phone rows for driving.
    if (!bCompact)
    {
        Line(FString::Printf(TEXT("CAMERA %s | C TO CYCLE"),
            ANSI_TO_TCHAR(latebrake::CameraViewName(Car->GetCameraView()))),
            Primary, false, HudTelemetryKind::Decorative);
    }

    // Measured in-game stopping projection, only while consecutive
    // validated chassis samples show sustained forward deceleration.
    // This is observational and never drives physics, rewards or timing.
    if (!bCompact && Car->GetObservedBrakeDistance().HasLiveEstimate())
    {
        const double BrakeMeters =
            Car->GetObservedBrakeDistance().GetDistanceMeters();
        Line(Mode->UsesMilesPerHour()
            ? FString::Printf(TEXT("BRAKE DIST EST %.0f ft (CURRENT RATE)"),
                BrakeMeters * 3.280839895)
            : FString::Printf(TEXT("BRAKE DIST EST %.0f m (CURRENT RATE)"),
                BrakeMeters), Primary);
    }

    // Read-only chassis traction diagnostic uses ACTUAL accepted WorldStatic
    // traces, not the XY road mask or assumed decorative wheel contacts.
    // Keep compact mobile and short screens focused on race/lap timing.
    if (!bCompact && VerticalPlan.MaxTelemetryLines >= 28)
    {
        const latebrake::ChassisContactReadout Contact =
            Car->GetGroundContactReadout();
        if (Contact.Live)
        {
            const TCHAR* GroundName =
                Contact.Status == latebrake::ChassisContactStatus::Full
                    ? TEXT("ROAD")
                    : Contact.Status == latebrake::ChassisContactStatus::Partial
                    ? TEXT("PARTIAL") : TEXT("AIRBORNE");
            Line(FString::Printf(
                TEXT("GROUND %s  %d/4 | TRACTION %d%%"),
                GroundName, Contact.QualifiedProbes,
                Contact.DriveTractionPercent),
                Contact.Status == latebrake::ChassisContactStatus::Full
                    ? Primary : Accent, false, HudTelemetryKind::Vehicle);
        }
    }

    // Prototype chassis-based tire condition: no tire sensor or certified
    // physical compound model. Preserve compact mobile gate/time priority.
    if (!bCompact && Car->GetTireCondition().HasValidSample())
    {
        Line(FString::Printf(TEXT("ARCADE GRIP %.0f%% | TIRE WEAR %.0f%%"),
            Car->GetTireCondition().GripMultiplier() * 100.0,
            Car->GetTireCondition().WearFraction() * 100.0), Primary, false, HudTelemetryKind::Vehicle);
    }
    // Optional human Arcade stability hint reports the actual bounded
    // throttle reduction from the last accepted live physical frame.
    // Keep compact and low-height HUDs reserved for lap/time/touch controls.
    if (!bCompact && VerticalPlan.MaxTelemetryLines >= 28 &&
        Car->GetSpinAssist().IsActive())
    {
        Line(FString::Printf(
            TEXT("SPIN ASSIST  %.0f%% POSITIVE THROTTLE TRIM"),
            Car->GetSpinAssist().CurrentReductionFraction() * 100.0),
            Accent, false, HudTelemetryKind::Vehicle);
    }
    // Optional arcade brake-temperature feedback uses measured service
    // brake demand and actual chassis velocity, not decorative wheel heat.
    // Keep compact mobile HUD space reserved for lap and input controls.
    if (!bCompact && VerticalPlan.MaxTelemetryLines >= 28 &&
        Car->GetBrakeHeat().HasValidSample() &&
        Car->GetBrakeHeat().HeatFraction() >= 0.60)
    {
        Line(FString::Printf(TEXT("BRAKE HEAT %.0f%% | SERVICE BRAKE %.0f%%"),
            Car->GetBrakeHeat().HeatFraction() * 100.0,
            Car->GetBrakeHeat().ServiceBrakeMultiplier() * 100.0), Accent, false, HudTelemetryKind::Vehicle);
    }
    // Sustained propulsion heat lowers normal, nitro and drafting motor
    // output. This is an arcade estimate, not a real engine sensor.
    // Compact and low-height layouts retain their race timing priority.
    if (!bCompact && VerticalPlan.MaxTelemetryLines >= 28 &&
        Car->GetEngineHeat().HasValidSample() &&
        Car->GetEngineHeat().HeatFraction() >= 0.64)
    {
        Line(FString::Printf(
            TEXT("ENGINE HEAT %.0f%% | MOTOR %.0f%%"),
            Car->GetEngineHeat().HeatFraction() * 100.0,
            Car->GetEngineHeat().MotorMultiplier() * 100.0), Accent, false, HudTelemetryKind::Vehicle);
    }
    // Actual high-speed hard chassis collisions can weaken engine and
    // lateral arcade performance until the next race reset. Damage is a
    // bounded race-only prototype; preserve limited mobile HUD space.
    if (!bCompact && VerticalPlan.MaxTelemetryLines >= 28 &&
        Car->GetCollisionDamage().DamageFraction() > 0.0)
    {
        Line(FString::Printf(
            TEXT("IMPACT DAMAGE %.0f%% | MOTOR %.0f%% | GRIP %.0f%%"),
            Car->GetCollisionDamage().DamageFraction() * 100.0,
            Car->GetCollisionDamage().MotorMultiplier() * 100.0,
            Car->GetCollisionDamage().LateralGripMultiplier() * 100.0),
            Accent, false, HudTelemetryKind::Vehicle);
    }
    // An optional desktop pit notice is derived from the ACTUAL player
    // vehicle and the shared deterministic service policy. The HUD may
    // offer wayfinding but cannot repair a car or advance race state.
    if (!bCompact && VerticalPlan.MaxTelemetryLines >= 28 &&
        Mode->IsRaceStartGreen() && !Race.IsFinished() &&
        !Mode->IsMenuOpen())
    {
        const latebrake::RacePitService& Pit = Car->GetPitService();
        if (Pit.IsInBay())
        {
            if (!Pit.IsArmed())
            {
                Line(FString::Printf(TEXT("PIT SERVICED %d | EXIT BAY TO REARM"),
                    Pit.StopCount()), Accent, false, HudTelemetryKind::Vehicle);
                const auto Summary=Car->GetPitJournal().Review(Pit.StopCount());
                if (Summary.Valid)
                {
                    const auto Receipt=Car->GetPitJournal().GetRecent(0);
                    Line(FString::Printf(
                        TEXT("RESTORED: DAMAGE %.0f pp | WEAR %.0f pp | BOOST %.0f pp"),
                        Receipt.DamageRestored*100.0, Receipt.WearRemoved*100.0,
                        Receipt.ChargeRestored*100.0), Primary, false, HudTelemetryKind::Vehicle);
                }
            }
            else
            {
                // Reflect actual last qualified RacePitService observation,
                // not HUD-estimated speed or independent scoring rules.
                switch (Pit.Guidance())
                {
                case latebrake::PitServiceGuidance::NoMaintenance:
                    Line(TEXT("PIT BAY | NO SERVICE NEEDED"), Primary, false, HudTelemetryKind::Vehicle);
                    break;
                case latebrake::PitServiceGuidance::SlowDown:
                    Line(TEXT("PIT: SLOW TO 4.3 KM/H OR LESS"), Accent, false, HudTelemetryKind::Urgent);
                    break;
                case latebrake::PitServiceGuidance::ReleaseThrottle:
                    Line(TEXT("PIT: RELEASE THROTTLE"), Accent, false, HudTelemetryKind::Urgent);
                    break;
                case latebrake::PitServiceGuidance::ReleaseNitro:
                    Line(TEXT("PIT: RELEASE NITRO"), Accent, false, HudTelemetryKind::Urgent);
                    break;
                case latebrake::PitServiceGuidance::SettleChassis:
                    Line(TEXT("PIT: SETTLE CHASSIS ON ROAD"), Accent, false, HudTelemetryKind::Urgent);
                    break;
                case latebrake::PitServiceGuidance::HoldButton:
                    Line(TEXT("PIT: HOLD P / Y FOR 2.5 SECONDS"), Accent, false, HudTelemetryKind::Urgent);
                    break;
                case latebrake::PitServiceGuidance::Servicing:
                    Line(FString::Printf(
                        TEXT("PIT: SERVICING %.0f%% | STOP %d"),
                        Pit.ProgressFraction() * 100.0,
                        Pit.StopCount() + 1), Accent, false, HudTelemetryKind::Urgent);
                    break;
                case latebrake::PitServiceGuidance::StopLimitReached:
                    Line(TEXT("PIT: ATTEMPT SERVICE LIMIT REACHED"), Accent, false, HudTelemetryKind::Urgent);
                    break;
                case latebrake::PitServiceGuidance::Completed:
                case latebrake::PitServiceGuidance::ExitToRearm:
                    Line(TEXT("PIT: EXIT THE BAY BEFORE ANOTHER STOP"), Accent, false, HudTelemetryKind::Urgent);
                    break;
                default:
                    Line(TEXT("PIT: WAIT FOR RACE / PHYSICS READINESS"), Primary, false, HudTelemetryKind::Urgent);
                    break;
                }
            }
        }
        else
        {
            const FVector Position = Car->GetActorLocation();
            const double DX = static_cast<double>(Position.X) -
                latebrake::RacePitBay.X;
            const double DY = static_cast<double>(Position.Y) -
                latebrake::RacePitBay.Y;
            const double DistanceCm = FMath::Sqrt(DX * DX + DY * DY);
            if (FMath::IsFinite(DistanceCm) && DistanceCm < 1500.0)
            {
                Line(FString::Printf(
                    TEXT("PIT: INNER SOUTH SHOULDER | %.0f m"),
                    DistanceCm / 100.0), Primary, false, HudTelemetryKind::Navigation);
            }
        }
    }

    // The independent off-track direction hint may appear immediately;
    // this readout reports only CONFIRMED road-surface motor/grip effects.
    // Do not consume limited compact or low-height HUD timing lines.
    if (!bCompact && VerticalPlan.MaxTelemetryLines >= 28 &&
        Car->GetSurfaceTraction().IsOffPavement())
    {
        Line(FString::Printf(
            TEXT("OFF-PAVEMENT TRACTION  MOTOR %.0f%% | GRIP %.0f%%"),
            latebrake::ArcadeSurfaceTraction::OffPavementMotorMultiplier * 100.0,
            latebrake::ArcadeSurfaceTraction::OffPavementGripMultiplier * 100.0),
            Accent, false, HudTelemetryKind::Vehicle);
    }

    // Optional, verified human-only aerodynamic *arcade* gameplay hint;
    // keep compact touch layouts focused on authoritative race status.
    if (!bCompact && Car->GetSlipstreamBoost().IsActive() &&
        Car->GetAppliedDraftBoostFraction() > 0.f)
    {
        Line(FString::Printf(TEXT("SLIPSTREAM +%.1f%% DRIVE"),
            Car->GetAppliedDraftBoostFraction() * 100.0), Primary, false, HudTelemetryKind::Vehicle);
    }
    else if (!bCompact && Mode->IsExperimentalFleetRequested() &&
        Car->GetAppliedDraftBoostFraction()>0.f)
    {
        const auto Draft=Car->GetFleetSlipstreamReadout();
        if (Draft.Active())
            Line(FString::Printf(TEXT("SLIPSTREAM AI %d | +%.1f%% DRIVE"),
                Draft.TargetSlot,Car->GetAppliedDraftBoostFraction()*100.0),Primary, false, HudTelemetryKind::Vehicle);
    }

    // The warning is pure HUD feedback. It must reset on pawn replacement,
    // checkpoint-session boundary and teleport, and must never influence
    // the real ordered checkpoint or award system.
    const uint64 CurrentWayfindingSession = Mode->GetCheckpointSessionRevision();
    const uint64 CurrentWayfindingTeleport = Car->GetTeleportRevision();
    if (LastWayfindingPawn.Get() != Car ||
        LastWayfindingSession != CurrentWayfindingSession ||
        LastWayfindingTeleport != CurrentWayfindingTeleport)
    {
        WrongWayHint.Reset();
        StuckHint.Reset();
        OffTrackHint.Reset();
        RivalProximityHint.Reset();
        RivalRelativeMotionHint.Reset();
        LastWayfindingPawn = Car;
        LastWayfindingSession = CurrentWayfindingSession;
        LastWayfindingTeleport = CurrentWayfindingTeleport;
    }
    const bool bWayfindingEligible =
        Mode->IsCircuitReadyForGameplay() && Mode->HasLocalPlayerDriver() &&
        !UGameplayStatics::IsGamePaused(this) &&
        !Mode->IsFocusLossGuardActive() &&
        !Mode->IsManualRacePauseActive() && !Race.IsFinished();
    const FVector WayfindingPosition = Car->GetActorLocation();
    const FVector WayfindingVelocity = Car->GetVelocity();

    // Use the same real, validated radar sample for desktop map and the
    // all-viewport warning. Time Attack, invalid physics and blocked race
    // states must never manufacture an opponent for the UI.
    const int32 CurrentRivalVerifiedRecoveries =
        Mode->GetRivalSuccessfulRecoveryCount();
    if (LastRivalVerifiedRecoveries != CurrentRivalVerifiedRecoveries)
    {
        RivalProximityHint.Reset();
        RivalRelativeMotionHint.Reset();
        LastRivalVerifiedRecoveries = CurrentRivalVerifiedRecoveries;
    }
    const bool bExperimentalFleet=Mode->IsExperimentalFleetRequested();
    const auto FleetReview=bExperimentalFleet?Mode->GetFleetRaceReview():latebrake::FleetRaceReview{};
    const bool bRivalRace = !bExperimentalFleet && !bTimeAttack && Mode->HasRival();
    FVector RivalWorldPosition = FVector::ZeroVector;
    const bool bRivalPositionVerified =
        bRivalRace && bWayfindingEligible &&
        Mode->TryGetRivalRadarPosition(RivalWorldPosition);
    const latebrake::RaceMiniMapSnapshot Radar =
        latebrake::BuildRaceMiniMapSnapshot(
            {WayfindingPosition.X, WayfindingPosition.Y},
            Car->GetActorRotation().Yaw,
            bWayfindingEligible, Race.GetNextCheckpoint(),
            bRivalRace,
            {RivalWorldPosition.X, RivalWorldPosition.Y},
            bRivalPositionVerified);
    // Read-only discrete comparison of already accepted directional gate
    // events. Direct radar distance NEVER determines who is ahead; two
    // vehicles at the same gate count could still be far apart on the road.
    // Skip tight mobile/low-height views and never display an unsupported
    // official race position or award.
    if (!bCompact && VerticalPlan.MaxTelemetryLines >= 28 &&
        bRivalPositionVerified)
    {
        latebrake::RivalGateGap GateGap;
        if (Mode->TryGetRivalCreditedGateGap(GateGap) &&
            (GateGap.PlayerCreditedGates > 0 ||
             GateGap.RivalCreditedGates > 0))
        {
            if (GateGap.Kind ==
                latebrake::RivalGateGapKind::PlayerMoreCreditedGates)
            {
                Line(FString::Printf(
                    TEXT("GATE GAP: YOU +%d VERIFIED (NOT RACE PLACE)"),
                    GateGap.CreditedGateDelta), Primary);
            }
            else if (GateGap.Kind ==
                     latebrake::RivalGateGapKind::RivalMoreCreditedGates)
            {
                Line(FString::Printf(
                    TEXT("GATE GAP: RIVAL +%d VERIFIED (NOT RACE PLACE)"),
                    -GateGap.CreditedGateDelta), Accent);
            }
            else if (GateGap.Kind ==
                     latebrake::RivalGateGapKind::SameCreditedGateCount)
            {
                // Equal credited gates alone cannot resolve the order.
                // Use measured chassis progress only on the SAME straight;
                // no inferred race rank, scoring authority or corner shortcut.
                const latebrake::RivalSameSegmentOrder Straight =
                    latebrake::CompareRivalSameSegment({
                        GateGap, Race.GetNextCheckpoint(),
                        {static_cast<double>(WayfindingPosition.X),
                         static_cast<double>(WayfindingPosition.Y)},
                        {static_cast<double>(RivalWorldPosition.X),
                         static_cast<double>(RivalWorldPosition.Y)},
                        bWayfindingEligible && Mode->IsRaceStartGreen()});
                if (Straight.Valid &&
                    Straight.Leader == latebrake::RivalSegmentLeader::Player)
                {
                    Line(FString::Printf(
                        TEXT("SAME GATES | YOU +%.1fm STRAIGHT (NOT RACE PLACE)"),
                        Straight.AlongRoadSeparationMeters), Primary);
                }
                else if (Straight.Valid &&
                         Straight.Leader == latebrake::RivalSegmentLeader::Rival)
                {
                    Line(FString::Printf(
                        TEXT("SAME GATES | RIVAL +%.1fm STRAIGHT (NOT RACE PLACE)"),
                        Straight.AlongRoadSeparationMeters), Accent);
                }
                else
                {
                    Line(TEXT("GATE GAP: SAME VERIFIED COUNT (NOT RACE PLACE)"),
                         Primary);
                }
            }
        }
    }
    // Optional SAME-GATE verified split timing on the true local clock.
    // It never claims official standing or updates race timing.
    if (!bCompact && VerticalPlan.MaxTelemetryLines >= 28 &&
        bRivalPositionVerified)
    {
        latebrake::RivalMatchedGateSplit Matched;
        if (Mode->TryGetLatestRivalMatchedGateSplit(Matched))
        {
            Line(FString::Printf(
                TEXT("SPLIT L%d G%d: RIVAL %+.2fs (NOT PLACE)"),
                Matched.LapNumber, Matched.GateNumber,
                Matched.RivalMinusPlayerSeconds),
                Matched.RivalMinusPlayerSeconds < 0.0 ? Accent : Primary, false, HudTelemetryKind::Pace);
        }
    }
    if (RivalProximityHint.Update(
            Radar, GetWorld()->GetDeltaSeconds(),
            bWayfindingEligible && bRivalRace))
    {
        Line(FString::Printf(
            bCompact ? TEXT("RIVAL CLOSE | %.0fm DIRECT")
                     : TEXT("RIVAL CLOSE | %.0fm DIRECT (ADVISORY)"),
            Radar.DirectRivalSeparationMeters), Accent, false, HudTelemetryKind::Urgent);
    }
    // This is a signed change in DIRECT radar separation, not placement,
    // impact probability or opponent speed. Short-lived/jittery observations
    // and teleport-sized discontinuities are deliberately suppressed.
    const latebrake::RivalRelativeMotionAdvice RivalTrend =
        RivalRelativeMotionHint.Update(
            Radar, GetWorld()->GetDeltaSeconds(),
            bWayfindingEligible && bRivalRace);
    if (RivalTrend.Trend == latebrake::RivalRelativeTrend::Closing)
    {
        Line(FString::Printf(
            bCompact ? TEXT("RIVAL CLOSING | %.0fm/s DIRECT")
                     : TEXT("RIVAL CLOSING | %.1fm/s DIRECT RATE"),
            RivalTrend.SeparationChangeMetersPerSecond), Accent, false, HudTelemetryKind::Urgent);
    }
    else if (!bCompact &&
             RivalTrend.Trend == latebrake::RivalRelativeTrend::Opening)
    {
        Line(FString::Printf(
            TEXT("RIVAL SEPARATING | %.1fm/s DIRECT RATE"),
            RivalTrend.SeparationChangeMetersPerSecond), Primary);
    }
    if (WrongWayHint.Update(
            {WayfindingPosition.X, WayfindingPosition.Y},
            {WayfindingVelocity.X, WayfindingVelocity.Y},
            GetWorld()->GetDeltaSeconds(), bWayfindingEligible))
    {
        Line(bCompact ? TEXT("WRONG WAY - TURN AROUND")
                      : TEXT("WRONG WAY - RETURN TO CIRCUIT DIRECTION"), Accent, false, HudTelemetryKind::Urgent);
    }
    // A second, independent advisory surfaces sustained off-pavement
    // driving and a bounded nearest-road direction. Its geometry uses
    // the same four strips as IsOnPavedSurface and never awards gates.
    const latebrake::CircuitPoint PlanarPosition{
        WayfindingPosition.X, WayfindingPosition.Y};
    if (OffTrackHint.Update(
            PlanarPosition, GetWorld()->GetDeltaSeconds(),
            bWayfindingEligible))
    {
        const latebrake::RoadReturnAdvice ToRoad =
            latebrake::AdviseReturnToCircuit(PlanarPosition);
        if (ToRoad.Valid && ToRoad.OffPavement)
        {
            const TCHAR* ReturnDirection =
                FMath::Abs(ToRoad.UnitDirection.X) >
                    FMath::Abs(ToRoad.UnitDirection.Y)
                    ? (ToRoad.UnitDirection.X >= 0.0 ? TEXT("EAST") : TEXT("WEST"))
                    : (ToRoad.UnitDirection.Y >= 0.0 ? TEXT("NORTH") : TEXT("SOUTH"));
            Line(FString::Printf(
                bCompact ? TEXT("OFF TRACK | ROAD %.0fm %s")
                         : TEXT("OFF TRACK | NEAREST PAVED ROAD %.0fm %s"),
                ToRoad.DistanceMeters, ReturnDirection), Accent, false, HudTelemetryKind::Urgent);
        }
    }
    // The source steward observes projected decorative wheel overlap.
    // Time penalties are already included in the authoritative clock.
    if (Mode->IsExperimentalFleetRequested())
    {
        const auto Fleet=Mode->GetFleetAttemptReadout();
        Line(FString::Printf(TEXT("EXPERIMENTAL GRID %d/6 | NO SAVED REWARDS"),
            Mode->GetPhysicalFleetCount()),Accent, false, HudTelemetryKind::Urgent);
        if (Fleet.Phase==latebrake::FleetAttemptPhase::Faulted)
            Line(TEXT("RESTART REQUIRED | FLEET UNAVAILABLE"),Accent,true, HudTelemetryKind::Blocking);
        else if (!Fleet.RunningAllowed)
            Line(TEXT("WAITING FOR VERIFIED SIX-CAR GRID"),Primary, false, HudTelemetryKind::Start);
        else if (FleetReview.ValidRoster && FleetReview.PlayerRouteValid)
        {
            Line(FString::Printf(TEXT("GATE COUNTS | MORE %d | SAME %d | FEWER %d"),
                FleetReview.MoreGates,FleetReview.SameGates,FleetReview.FewerGates),Primary, false, HudTelemetryKind::Pace);
            if (FleetReview.UnavailableRivals>0)
                Line(FString::Printf(TEXT("AI EVIDENCE UNAVAILABLE %d"),FleetReview.UnavailableRivals),Accent, false, HudTelemetryKind::Context);
            if (FleetReview.SameGates>0 && !bCompact)
            {
                Line(FString::Printf(TEXT("SAME STRAIGHT | YOU AHEAD %d | AI AHEAD %d | CLOSE %d"),
                    FleetReview.StraightPlayerAhead,FleetReview.StraightRivalAhead,
                    FleetReview.StraightClose),Primary);
                if (FleetReview.StraightUnavailable>0)
                    Line(FString::Printf(TEXT("STRAIGHT COMPARISON UNAVAILABLE %d"),
                        FleetReview.StraightUnavailable),Accent);
            }
            if (!bCompact && FleetReview.Decisions.Valid && FleetReview.Decisions.CurrentRivals>0)
                Line(FString::Printf(TEXT("AI %d/5 | BRAKE %d | HOLD %d | PASS %d | GAP %d"),
                    FleetReview.Decisions.CurrentRivals,FleetReview.Decisions.CurrentBraking,
                    FleetReview.Decisions.CurrentTrafficHold,FleetReview.Decisions.CurrentPassing,
                    FleetReview.Decisions.CurrentHeadwayRestricted),Primary);
            const auto& Traffic=FleetReview.Traffic;
            if (Traffic.Valid && Traffic.StrongestSlot>=1 &&
                Traffic.StrongestSlot<latebrake::StartGridCapacity)
            {
                const auto& Threat=Traffic.Rivals[static_cast<std::size_t>(Traffic.StrongestSlot-1)];
                if (Threat.Slot==Traffic.StrongestSlot)
                    Line(FString::Printf(TEXT("AI %d | %s | %s %.1fm"),
                        Threat.Slot,UTF8_TO_TCHAR(latebrake::FleetTrafficDirectionName(Threat.Direction)),
                        UTF8_TO_TCHAR(latebrake::FleetTrafficSeverityName(Threat.Severity)),
                        Threat.CentreDistanceCm/100.0),Accent,true, HudTelemetryKind::Urgent);
            }
            const auto& Timing=FleetReview.Timing;
            if (Timing.CommonCohortValid)
                Line(FString::Printf(TEXT("MATCHED G%d | AI EARLIER %d | CLOSE %d | LATER %d"),
                    Timing.CohortOrdinal,Timing.CohortEarlier,Timing.CohortUncertain,Timing.CohortLater),Primary, false, HudTelemetryKind::Pace);
            else if (Timing.ValidPlayer && Timing.MatchedRivals>0)
                Line(FString::Printf(TEXT("MATCHED ACTIVE-CLOCK SPLITS %d/5 | NOT RANK"),
                    Timing.MatchedRivals),Primary, false, HudTelemetryKind::Pace);
            if (!bCompact && Timing.CohortSector.Valid)
            {
                const auto& Sector=Timing.CohortSector;
                Line(FString::Printf(TEXT("SECTOR G%d | AI GAINED %d | CLOSE %d | LOST %d"),
                    Sector.ToOrdinal,Sector.RivalsGained,Sector.RivalsClose,Sector.RivalsLost),
                    Primary,false,HudTelemetryKind::Pace);
            }
            if (!bCompact)
            {
                for(const auto& Row:FleetReview.Rivals)
                {
                    if (!Row.RouteEvidenceValid) continue;
                    const auto& Timing=FleetReview.Timing.Rivals[static_cast<std::size_t>(Row.Slot-1)];
                    if (Timing.Availability==latebrake::FleetTimingAvailability::Matched)
                    {
                        const FString Delta=Timing.Relation==latebrake::FleetTimingRelation::SameClockWindow
                            ? TEXT("CLOSE") : FString::Printf(TEXT("%+.1fs"),Timing.RivalMinusPlayerSeconds);
                        // Preserve the existing single-line per rival budget.
                        // A suffix labels the matched sector, not official rank.
                        FString Detail=FString::Printf(TEXT("AI %d | G%d %s | %d/%d LAPS"),
                            Row.Slot,Timing.CommonOrdinal,*Delta,Row.CompletedLaps,
                            FleetReview.RequiredLaps);
                        if (Timing.PreviousSectorTrend!=latebrake::FleetSectorTrend::Unavailable)
                            Detail+=FString::Printf(TEXT(" | %s"),
                                UTF8_TO_TCHAR(latebrake::FleetSectorTrendName(Timing.PreviousSectorTrend)));
                        Line(Detail,Primary);
                    }
                    else if (Row.Straight.Valid)
                    {
                        if (Row.Straight.Leader==latebrake::RivalSegmentLeader::TooClose)
                            Line(FString::Printf(TEXT("AI %d | SAME STRAIGHT | CLOSE"),Row.Slot),Primary);
                        else
                            Line(FString::Printf(TEXT("AI %d | SAME STRAIGHT | %s %.1fm"),
                                Row.Slot,Row.Straight.Leader==latebrake::RivalSegmentLeader::Player
                                    ? TEXT("YOU AHEAD"):TEXT("AI AHEAD"),
                                Row.Straight.AlongRoadSeparationMeters),Primary);
                    }
                    else if (Row.RouteFinished)
                        Line(FString::Printf(TEXT("AI %d | ROUTE COMPLETE"),Row.Slot),Primary);
                    else
                        Line(FString::Printf(TEXT("AI %d | LAPS %d/%d | NEXT %d"),
                            Row.Slot,Row.CompletedLaps,FleetReview.RequiredLaps,Row.NextGate+1),Primary);
                }
            }
        }
        else Line(TEXT("FLEET ROUTE EVIDENCE UNAVAILABLE"),Accent, false, HudTelemetryKind::Context);
    }
    const auto TrackReport=Mode->GetTrackLimits().Snapshot();
    if (bWayfindingEligible)
    {
        const auto Notice=Mode->GetTrackLimits().Notice(Race.GetElapsedSeconds());
        if (Notice.Event==latebrake::TrackLimitsEvent::PenaltyApplied)
            Line(TEXT("TRACK LIMITS | +5s INCLUDED IN TIME"), Accent, false, HudTelemetryKind::Urgent);
        else if (Notice.Event==latebrake::TrackLimitsEvent::PenaltyRefused)
            Line(TEXT("TRACK LIMIT CHARGE REFUSED | NO FEE"), Accent, false, HudTelemetryKind::Urgent);
        else if (Notice.Event==latebrake::TrackLimitsEvent::ViolationRecorded)
            Line(FString::Printf(TEXT("TRACK LIMITS | VIOLATION %d"),
                TrackReport.Violations), Accent, false, HudTelemetryKind::Urgent);
        else if (TrackReport.Warning && !TrackReport.PendingCleanRejoin)
            Line(TEXT("TRACK LIMIT WARNING | RETURN TO PAVEMENT"), Accent, false, HudTelemetryKind::Urgent);
        if (!bCompact && TrackReport.Violations>0)
            Line(FString::Printf(TEXT("TRACK LIMITS %d | CHARGES %d"),
                TrackReport.Violations,TrackReport.Penalties), Primary);
    }

    // Guidance is projected from the actual next authoritative gate;
    // the direct-line range is NOT a track distance or a scoring shortcut.
    const latebrake::CircuitRouteAdvice RouteAdvice =
        latebrake::AdviseCircuitRoute(
            Race.GetNextCheckpoint(),
            {WayfindingPosition.X, WayfindingPosition.Y},
            Car->GetActorRotation().Yaw, bWayfindingEligible);
    if (RouteAdvice.Valid && (!bCompact || RouteAdvice.Approaching))
    {
        const TCHAR* Hint = TEXT("STRAIGHT");
        switch (RouteAdvice.Hint)
        {
        case latebrake::RouteHint::Left: Hint = TEXT("LEFT"); break;
        case latebrake::RouteHint::Right: Hint = TEXT("RIGHT"); break;
        case latebrake::RouteHint::TurnAround: Hint = TEXT("TURN AROUND"); break;
        default: break;
        }
        Line(FString::Printf(
            bCompact ? TEXT("NEXT GATE %.0fm | %s")
                     : TEXT("DIRECT TO NEXT GATE %.0fm | BEARING %s"),
            RouteAdvice.DirectDistanceMeters, Hint), Primary, false, HudTelemetryKind::Navigation);
    }

    // Optional compact drift feedback, AFTER authentic lap/clock and
    // wayfinding lines; bounded HUD budget may hide it on small phones.
    // Display only measured, qualified in-game drift, never credits.
    if (bCompact && Car->GetDriftMeter().HasActiveCombo())
    {
        Line(FString::Printf(TEXT("DRIFT %.0f | x%.2f"),
            Car->GetDriftMeter().GetCurrentComboPoints(),
            Car->GetDriftMeter().GetCurrentComboMultiplier()), Accent, false, HudTelemetryKind::Vehicle);
    }

    if (!bCompact)
    {
        const latebrake::DrivingSessionStats& DriveStats =
            Car->GetDrivingStats();
        if (DriveStats.GetAcceptedSamples() > 0)
        {
            Line(FString::Printf(
                TEXT("DRIVE DATA  %.2f km | PEAK %.0f km/h | BRAKES %d"),
                DriveStats.GetDistanceKm(),
                DriveStats.GetPeakSpeedKmH(),
                DriveStats.GetBrakeApplications()), Primary);
            Line(FString::Printf(
                TEXT("MOTION  %.1fs BRAKING | %.1fs HIGH SIDE SLIP"),
                DriveStats.GetBrakingSeconds(),
                DriveStats.GetHighSlipSeconds()), Primary);
            const latebrake::VehicleGForceMeter& G =
                Car->GetVehicleGForceMeter();
            if (G.GetAcceptedPairs() > 0)
            {
                Line(FString::Printf(
                    TEXT("CHASSIS G (EST)  LONG %+.2fg | LAT %+.2fg"),
                    G.GetLiveLongitudinalG(), G.GetLiveLateralG()), Primary);
            }
            // Optional signed direction-of-motion estimate from real
            // chassis motion, never the player's steering command.
            const latebrake::ChassisSlipAngleMeter& Slip =
                Car->GetChassisSlipAngleMeter();
            // Do not let optional extra telemetry consume the limited line
            // budget on a 720p window before the essential lap timings.
            if (Slip.HasLiveReading() && VerticalPlan.MaxTelemetryLines >= 28)
            {
                Line(FString::Printf(
                    TEXT("CHASSIS SLIP (EST)  %+.1f deg | HIGH-ANGLE %.1fs"),
                    Slip.GetLiveDegrees(), Slip.GetHighAngleSeconds()),
                    Primary);
            }
            // Visually styled combo, never official race classification.
            const latebrake::DriftComboMeter& Drift =
                Car->GetDriftMeter();
            if (Drift.HasActiveCombo())
            {
                Line(FString::Printf(
                    TEXT("DRIFT %.0f pts | x%.2f | %.1fs"),
                    Drift.GetCurrentComboPoints(),
                    Drift.GetCurrentComboMultiplier(),
                    Drift.GetCurrentComboSeconds()), Accent, false, HudTelemetryKind::Vehicle);
            }
        }
    }


    if (!bCompact)
    {
        Line(FString::Printf(TEXT("CURRENT LAP  %.2fs  |  LAST  %.2fs"),
            Race.GetCurrentLapSeconds(), Race.GetLastLapSeconds()), Primary, false, HudTelemetryKind::Pace);
        Line(FString::Printf(TEXT("FASTEST LAP  %.2fs  |  LAST SPLIT  %.2fs"),
            Race.GetBestLapSeconds(), Race.GetLastSectorSeconds()), Primary, false, HudTelemetryKind::Pace);
        // Source-only run-local accounting, not an extra charge or refund.
        // Charged time is already part of TIME, sector and final lap clocks.
        if (Race.GetTimePenaltyCount() > 0)
        {
            Line(FString::Printf(TEXT("TIME PENALTIES  %d  |  +%.2fs ALREADY IN TIME"),
                Race.GetTimePenaltyCount(), Race.GetTotalPenaltySeconds()), Primary, false, HudTelemetryKind::Pace);
            if (!Race.IsFinished() && Race.GetCurrentLapPenaltySeconds() > 0.0)
            {
                Line(FString::Printf(TEXT("THIS LAP PENALTIES  +%.2fs (IN LAP TIME)"),
                    Race.GetCurrentLapPenaltySeconds()), Primary, false, HudTelemetryKind::Pace);
            }
        }
        // Estimate based only on actual completed timed laps. Never
        // display a fabricated finish pace before the first valid lap.
        if (Mode->IsPracticeRace())
        {
            const auto PracticeGate=Mode->GetPracticeGateReview();
            if (PracticeGate.Valid && PracticeGate.Latest.Valid)
                Line(FString::Printf(TEXT("SESSION REF L%d G%d | %+.2fs | FEES %+.2fs"),
                    PracticeGate.Latest.Lap,PracticeGate.Latest.Gate+1,
                    PracticeGate.Latest.TotalDeltaSeconds,PracticeGate.Latest.FeeDeltaSeconds),
                    PracticeGate.Latest.TotalDeltaSeconds<=0.0?Primary:Accent,
                    false,HudTelemetryKind::Pace);
            else if (PracticeGate.ReferenceAvailable && !PracticeGate.EvidenceRejected)
                Line(FString::Printf(TEXT("SESSION REF %.2fs | WAITING FOR FIRST GATE"),
                    PracticeGate.ReferenceFinishSeconds),Accent,false,HudTelemetryKind::Pace);
        }
        const auto GatePace = latebrake::ProjectGateAwareRacePace(Race);
        if (GatePace.Status == latebrake::GatePaceStatus::Estimated)
        {
            Line(FString::Printf(
                TEXT("REF LAP %d | GATE %d | EST. FINISH %.1fs"),
                GatePace.ReferenceLapNumber, GatePace.NextGateIndex+1,
                GatePace.EstimatedFinishSeconds), Accent);
        }
        else if (GatePace.Status == latebrake::GatePaceStatus::CurrentSectorOverdue)
        {
            Line(FString::Printf(
                TEXT("GATE %d PAST REF PACE | FINISH EST. UNAVAILABLE"),
                GatePace.NextGateIndex+1), Accent);
        }
        else if (!Race.GetMeasuredLapSplits().BestReference().Complete)
        {
            // Older timed-lap fallback is only allowed before a complete
            // measured reference exists. An invalid current gate prefix
            // must not be hidden by reverting to the lap-average estimate.
            const latebrake::LiveRacePaceProjection Pace =
                latebrake::ProjectLiveRacePace(Race);
            if (Pace.Valid)
            {
                Line(FString::Printf(TEXT("PACE  %.1fs/lap (%d recent) | EST. FINISH  %.1fs"),
                    Pace.ReferenceLapSeconds, Pace.SampledLaps,
                    Pace.ProjectedFinishSeconds), Accent);
            }
        }
        // Exact gate clock delta to one completed reference lap.
        // It remains a discrete gate observation, not live positional gap.
        const auto GateReference = Race.GetMeasuredLapSplits().LatestGate();
        if (GateReference.Valid)
        {
            Line(FString::Printf(
                TEXT("GATE %d | VS FEE-FREE LAP %d  %+.2fs"),
                GateReference.GateIndex+1, GateReference.ReferenceLapNumber,
                GateReference.CumulativeDeltaSeconds),
                GateReference.CumulativeDeltaSeconds <= 0.0 ? Primary : Accent, false, HudTelemetryKind::Pace);
        }
        else if (Race.GetMeasuredLapSplits().LastComparison().Valid &&
                 Race.GetNextCheckpoint()==0)
        {
            const auto& Last = Race.GetMeasuredLapSplits().LastComparison();
            Line(FString::Printf(TEXT("LAST LAP VS FEE-FREE LAP %d  %+.2fs"),
                Last.ReferenceLapNumber, Last.DeltaSeconds),
                Last.DeltaSeconds <= 0.0 ? Primary : Accent, false, HudTelemetryKind::Pace);
        }
        // A within-run best-sector potential, not a promised finish time.
        // Wait for an actual timed lap and complete positive split history.
        const latebrake::CurrentLapPotential Potential =
            latebrake::EstimateCurrentLapPotential(Race);
        if (Potential.Valid)
        {
            Line(FString::Printf(
                TEXT("LAP POTENTIAL (BEST SPLITS)  %.1fs  |  VS BEST  %+.1fs"),
                Potential.PotentialLapSeconds,
                Potential.DeltaToBestLapSeconds), Accent);
        }
        // Compare the unfinished split against an already measured best
        // of the SAME sector, never against another checkpoint's pace.
        const auto Motion=Mode->GetPlayerSectorMotionReview();
        if (Motion.Valid && Motion.LastComparison.Valid && !bCompact)
            Line(FString::Printf(TEXT("LAST G%d | %+.2fs vs L%d | sampled mean %+.0f km/h"),
                Motion.LastComparison.Gate+1,Motion.LastComparison.TimeDeltaSeconds,
                Motion.LastComparison.ReferenceLap,Motion.LastComparison.MeanSpeedDeltaKmh),Primary, false, HudTelemetryKind::Pace);
        const latebrake::LiveSectorTarget SectorTarget =
            latebrake::MeasureLiveSectorTarget(Race);
        if (SectorTarget.Valid)
        {
            if (SectorTarget.OverBest)
            {
                Line(FString::Printf(
                    TEXT("SECTOR %d  OVER PREVIOUS BEST  +%.1fs"),
                    SectorTarget.SectorIndex + 1,
                    SectorTarget.SecondsOverBest), Accent, false, HudTelemetryKind::Pace);
            }
            else
            {
                Line(FString::Printf(
                    TEXT("SECTOR %d  %.1fs UNTIL PREVIOUS BEST"),
                    SectorTarget.SectorIndex + 1,
                    SectorTarget.SecondsUntilBest), Primary, false, HudTelemetryKind::Pace);
            }
        }
        if (Race.GetLastSectorIndex() >= 0)
        {
            // Compare a split only with the previous best of its own sector.
            // Negative values mean faster. No prior record = no delta claim.
            if (Race.HasLastSectorComparison())
            {
                Line(FString::Printf(TEXT("SECTOR %d  %.2fs  |  DELTA %+.2fs"),
                    Race.GetLastSectorIndex() + 1,
                    Race.GetLastSectorSeconds(),
                    Race.GetLastSectorDeltaSeconds()), Primary, false, HudTelemetryKind::Pace);
            }
            else
            {
                Line(FString::Printf(TEXT("SECTOR %d  %.2fs  |  FIRST SPLIT"),
                    Race.GetLastSectorIndex() + 1,
                    Race.GetLastSectorSeconds()), Primary, false, HudTelemetryKind::Pace);
            }
        }
        const double IdealLap = Race.GetTheoreticalBestLapSeconds();
        if (IdealLap > 0.0)
        {
            // This is a mathematical sum from the CURRENT run, not an
            // achieved personal best or a persisted global leaderboard time.
            Line(FString::Printf(TEXT("THEORETICAL LAP (THIS RUN)  %.2fs"),
                IdealLap), Accent);
        }
        if (Mode->GetPersonalBestLapSeconds() > 0.f)
        {
            Line(FString::Printf(TEXT("ALL-TIME FASTEST LAP  %.2fs"),
                Mode->GetPersonalBestLapSeconds()), Accent, false, HudTelemetryKind::Decorative);
        }
        if (!bTimeAttack && !bExperimentalFleet)
        {
            Line(Mode->HasRival()
                ? FString::Printf(TEXT("RIVAL ROUTE  %d/%d LAPS | RECOVERY ATTEMPTS  %d%s"),
                    Mode->GetRivalApproximateLaps(), Mode->GetRivalPlannedLaps(),
                    Mode->GetRivalRecoveryCount(),
                    Mode->HasRivalFinishedRoute() ? TEXT(" | DONE") : TEXT(""))
                : FString(TEXT("RIVAL UNAVAILABLE")), Primary, false, HudTelemetryKind::Context);
            if (Mode->HasRival() && Mode->GetRivalRecoveryCount() > 0)
            {
                Line(FString::Printf(
                    TEXT("RIVAL TELEPORTS VERIFIED %d | REJECTED %d"),
                    Mode->GetRivalSuccessfulRecoveryCount(),
                    Mode->GetRivalFailedRecoveryCount()), Primary);
            }
        }
    }

    // Live north-up radar: same original collision-bearing asphalt and
    // real actor observations, with a dedicated protected screen lane.
    if (RadarLayout.Valid)
    {
        const auto Clusters=bExperimentalFleet && bWayfindingEligible
            ? latebrake::GroupFleetRadar(FleetReview,0.075):latebrake::FleetRadarClusters{};
        const bool bPitReady=Mode->IsCircuitReadyForGameplay() &&
            latebrake::IsOnPavedSurface(latebrake::RacePitBay);
        const auto Presentation=latebrake::BuildHudRadarPresentation(
            RadarLayout,Radar,Clusters,bExperimentalFleet,bPitReady);
        if(Presentation.Valid)
        {
            const float S=static_cast<float>(RadarLayout.Scale);
            const FLinearColor Panel(0.018f,0.034f,0.062f,0.92f);
            const FLinearColor Road(0.25f,0.31f,0.36f,0.98f);
            const FLinearColor Barrier(0.46f,0.35f,0.29f,0.95f);
            const FLinearColor PlayerColor(0.08f,0.80f,0.95f);
            const FLinearColor RivalColor(1.f,0.39f,0.23f);
            const FLinearColor PitColor(0.23f,0.96f,0.70f);
            const auto Rect=[&](const latebrake::DesktopMenuMouseRect& R,const FLinearColor& Color)
            {
                if(!latebrake::ValidHudRadarRect(R))return;
                DrawRect(Color,static_cast<float>(R.X),static_cast<float>(R.Y),
                    static_cast<float>(R.Width),static_cast<float>(R.Height));
            };
            const auto Label=[&](const FString& Value,const latebrake::DesktopMenuMouseRect& R,
                const FLinearColor& Color,float TextScale)
            {
                UFont* Font=GEngine->GetSmallFont();
                float W=0.f,H=0.f;
                if(!Font)return;
                GetTextSize(Value,W,H,Font,TextScale);
                if(!FMath::IsFinite(W)||!FMath::IsFinite(H)||W<=0||H<=0||
                    W>R.Width||H>R.Height)return;
                DrawText(Value,Color,static_cast<float>(R.X+(R.Width-W)*0.5),
                    static_cast<float>(R.Y+(R.Height-H)*0.5),Font,TextScale);
            };
            Rect(RadarLayout.Panel,Panel);
            Rect({RadarLayout.Panel.X,RadarLayout.Panel.Y,RadarLayout.Panel.Width,2.0*S},Accent);
            Label(TEXT("RACE RADAR / NORTH UP"),RadarLayout.Title,Accent,0.80f*S);
            Rect(RadarLayout.Map,FLinearColor(0.09f,0.14f,0.17f,1.f));
            for(int32 I=0;I<Presentation.Roads.AsphaltCount;++I)
                Rect(Presentation.Roads.Asphalt[static_cast<std::size_t>(I)],Road);
            for(int32 I=0;I<Presentation.Roads.BarrierCount;++I)
                Rect(Presentation.Roads.Barriers[static_cast<std::size_t>(I)],Barrier);
            std::array<FString,latebrake::HudRadarMaximumMarkers> Names{};
            std::array<FLinearColor,latebrake::HudRadarMaximumMarkers> Colors{};
            std::array<latebrake::HudRadarLabelMeasure,latebrake::HudRadarMaximumMarkers> Measures{};
            // Draw route/pit, physical rival group and player in that
            // order; the player heading is clipped into the map.
            for(int32 I=0;I<Presentation.Count;++I)
            {
                const auto Index=static_cast<std::size_t>(I);
                const auto& Marker=Presentation.Markers[Index];
                auto& Name=Names[Index];
                auto& Color=Colors[Index];
                switch(Marker.Kind)
                {
                case latebrake::HudRadarMarkerKind::NextGate:
                    Color=Accent;Name=TEXT("GATE");break;
                case latebrake::HudRadarMarkerKind::Pit:
                    Color=PitColor;Name=TEXT("PIT");break;
                case latebrake::HudRadarMarkerKind::Player:
                    Color=PlayerColor;Name=TEXT("YOU");break;
                case latebrake::HudRadarMarkerKind::Rival:
                    Color=RivalColor;Name=TEXT("AI");break;
                case latebrake::HudRadarMarkerKind::Fleet:
                    Color=RivalColor;
                    if(Marker.Count>1)Name=FString::Printf(TEXT("AI x%d"),Marker.Count);
                    else for(int32 Slot=1;Slot<latebrake::StartGridCapacity;++Slot)
                        if((Marker.SlotMask&(1u<<static_cast<unsigned>(Slot)))!=0u)
                            Name=FString::Printf(TEXT("AI%d"),Slot);
                    break;
                default:continue;
                }
                Rect(Marker.Body,Color);
                if(Marker.Nose.Valid)
                    DrawLine(Marker.Center.X,Marker.Center.Y,Marker.Nose.X,Marker.Nose.Y,Color,1.8f*S);
                float W=0.f,H=0.f;
                if(GEngine->GetSmallFont() && !Name.IsEmpty())
                {
                    GetTextSize(Name,W,H,GEngine->GetSmallFont(),0.68f*S);
                    Measures[Index]={true,static_cast<double>(W),static_cast<double>(H)};
                }
            }
            const auto Labels=latebrake::PlaceHudRadarLabels(RadarLayout,Presentation,Measures);
            if(Labels.Valid)
            {
                for(int32 I=0;I<Labels.Count;++I)
                {
                    const auto& P=Labels.Labels[static_cast<std::size_t>(I)];
                    const auto Index=static_cast<std::size_t>(P.MarkerIndex);
                    DrawText(Names[Index],Colors[Index],static_cast<float>(P.Bounds.X),
                        static_cast<float>(P.Bounds.Y),GEngine->GetSmallFont(),0.68f*S);
                }
            }
            FString Status;
            if(!Presentation.PlayerVisible)Status=TEXT("PLAYER POSITION UNAVAILABLE");
            else if(bExperimentalFleet)
                Status=FString::Printf(TEXT("AI OBSERVED %d/5 | NOT RANK"),Presentation.ObservedRivals);
            else if(Presentation.RivalDistanceValid)
                Status=FString::Printf(TEXT("RIVAL %.0fm DIRECT"),Presentation.RivalDistanceMeters);
            else Status=TEXT("NEXT VERIFIED GATE");
            Label(Status,RadarLayout.Status,Primary,0.74f*S);
        }
    }

    if (bCompact)
    {
        // Reserve the lower third for large phone touch targets instead of
        // letting garage details crowd into the steering and pedal pads.
        Line(FString::Printf(TEXT("%s  |  %s"),
            Car->GetHandlingMode() == ELatebrakeHandlingMode::Arcade
                ? TEXT("ARCADE") : TEXT("SIM-INSPIRED"),
            UTF8_TO_TCHAR(latebrake::GarageState::Definition(Car->GetSelectedVehicleId()).Name)), Primary);
        Line(FString::Printf(TEXT("CREDITS  %d"), Mode->GetTotalCredits()), Accent, false, HudTelemetryKind::Decorative);
    }
    else
    {
        if (Mode->GetEventBestSeconds() > 0.f)
        {
            Line(FString::Printf(TEXT("BEST EVENT  %.2fs"),
                Mode->GetEventBestSeconds()), Primary, false, HudTelemetryKind::Decorative);
        }
        Line(Car->GetHandlingMode() == ELatebrakeHandlingMode::Arcade
            ? TEXT("HANDLING  ARCADE") : TEXT("HANDLING  SIM-INSPIRED"), Primary);
        const auto ActiveTrial=Mode->GetActivePracticeTrial();
        if (ActiveTrial.Enabled)
        {
            Line(FString::Printf(TEXT("TRIAL %s | E%d/G%d | NOT SAVED"),
                UTF8_TO_TCHAR(latebrake::GarageState::Definition(ActiveTrial.Key.Selected).Name),
                ActiveTrial.Key.Engine,ActiveTrial.Key.Grip),Accent,false,HudTelemetryKind::Pace);
        }
        else
        {
        Line(FString::Printf(TEXT("GARAGE  %s"), *Mode->GetSelectedVehicleName()), Accent, false, HudTelemetryKind::Decorative);
        Line(FString::Printf(TEXT("ENGINE %d/3 (NEXT %d) | GRIP %d/3 (NEXT %d)"),
            Mode->GetEngineUpgradeLevel(), Mode->GetNextEngineUpgradeCost(),
            Mode->GetGripUpgradeLevel(), Mode->GetNextGripUpgradeCost()), Primary, false, HudTelemetryKind::Decorative);
        const int32 Cost = Mode->GetNextLockedVehicleCost();
        Line(Cost > 0
            ? FString::Printf(TEXT("NEXT CAR UNLOCK  %d CREDITS"), Cost)
            : FString(TEXT("ALL PROTOTYPE PROFILES UNLOCKED")), Primary, false, HudTelemetryKind::Decorative);
        Line(FString::Printf(TEXT("CREDITS  %d"), Mode->GetTotalCredits()), Accent, false, HudTelemetryKind::Decorative);
        Line(Mode->GetGarageFeedback(), Primary, false, HudTelemetryKind::Decorative);
        }
    }
    // Dedicated warning baseline is independent of optional text overflow.
    // A save failure must remain visible after all racing stats are clipped.
    if (Mode->HasProgressSaveError() && VerticalPlan.Valid)
    {
        const FString SaveMessage = FitHudText(
            bTouchHUD ? TEXT("SAVE FAILED - PROGRESS NOT STORED")
                      : TEXT("WARNING: LOCAL PROGRESS COULD NOT BE SAVED"),
            GEngine->GetSmallFont(), Scale);
        if (!SaveMessage.IsEmpty())
        {
            DrawText(SaveMessage, Accent, Left,
                static_cast<float>(VerticalPlan.SaveWarningY),
                GEngine->GetSmallFont(), Scale);
        }
    }

    if (Race.IsFinished())
    {
        // A finished result is only displayed when its clock was valid and
        // recordable. "Gap to ideal" is within-run sector potential, not
        // an achieved all-time lap or a fabricated best.
        const latebrake::FinishedRaceInsights Insights =
            latebrake::BuildFinishedRaceInsights(Race);
        if (Insights.Valid && !bCompact)
        {
            if (Insights.HasTheoreticalGap)
            {
                Line(FString::Printf(
                    TEXT("BEST LAP %.2fs  |  GAP TO IDEAL %.2fs"),
                    Insights.BestLapSeconds,
                    Insights.BestToTheoreticalGapSeconds), Accent, false, HudTelemetryKind::Pace);
            }
            if (Insights.HasLapSpread)
            {
                Line(FString::Printf(
                    TEXT("TIMED LAP SPREAD  %.2fs  (%d LAPS)"),
                    Insights.LapSpreadSeconds, Insights.TimedLaps), Primary);
            }
            if (Insights.HasLatestVsPrevious)
            {
                Line(FString::Printf(
                    TEXT("FINAL LAP vs PREVIOUS  %+.2fs (+ SLOWER)"),
                    Insights.LatestVsPreviousDeltaSeconds), Primary);
            }
        }
        if (!latebrake::CanAwardFinishedRace(Race))
        {
            Line(TEXT("FINISH NOT RECORDABLE - UNTIMED LAP OR INVALID CLOCK"), Accent, false, HudTelemetryKind::Blocking);
        }
        else if (Mode->IsPracticeRace())
        {
            Line(TEXT("PRACTICE COMPLETE | NO SAVED REWARDS"), Accent, false, HudTelemetryKind::Pace);
        }
        else
        {
            Line(FString::Printf(TEXT("EVENT REWARD  +%d CREDITS"),
                Mode->GetLastRaceCredits()), Accent, false, HudTelemetryKind::Pace);
            if (Mode->IsCareerRace())
            {
                const auto Award = Mode->GetLastCareerAward();
                Line(FString::Printf(TEXT("CAREER MEDAL %d/3  |  SERIES BONUS +%d"),
                    static_cast<int32>(Award.Medal), Award.ChampionshipBonus), Accent, false, HudTelemetryKind::Pace);
            }
        }
    }
    else if (!bCompact)
    {
        Line(Mode->GetCareerSelectionFeedback(), Primary, false, HudTelemetryKind::Decorative);
    }
    const auto SelectedTelemetry=TelemetryQueue.Select(
        Mode->GetHudTelemetryMode(),TelemetryRowLimit);
    latebrake::DrawSelectedHudTelemetry(SelectedTelemetry,[&](int32 Index)
    {
        if (!TelemetryRows.IsValidIndex(Index) ||
            DrawnTelemetryLines >= VerticalPlan.MaxTelemetryLines ||
            DrawnTelemetryLines >= TelemetryRowLimit)
            return false;
        const auto& Row=TelemetryRows[Index];
        const auto& Content=Row.Content;
        UFont* Font=Row.Heading?GEngine->GetMediumFont():GEngine->GetSmallFont();
        const float TextScale=Scale*(Row.Heading?1.08f:1.0f);
        const FString Fitted = FitHudText(Content, Font, TextScale);
        if (Fitted.IsEmpty()) return false;
        DrawText(Fitted,Row.Color,Left,Y,Font,TextScale);
        ++DrawnTelemetryLines;
        Y+=Step;
        return true;
    });

    // A reserved lower status baseline stays visible even when the
    // bounded telemetry above exhausts every available row.
    if (VerticalPlan.Valid)
    {
        const float StatusY = static_cast<float>(VerticalPlan.RaceStatusY);
        if (UGameplayStatics::IsGamePaused(this) ||
            Mode->IsManualRacePauseActive())
        {
            const FString PauseMessage = FitHudText(
                bTouchHUD ? TEXT("PAUSED - TAP PAUSE")
                          : TEXT("PAUSED  -  ESC TO RESUME"),
                GEngine->GetSmallFont(), Scale);
            if (!PauseMessage.IsEmpty())
            {
                DrawText(PauseMessage, Accent, Left,
                    StatusY, GEngine->GetSmallFont(), Scale);
            }
        }
        else if (Race.IsFinished())
        {
            const FString FinishMessage = FitHudText(
                latebrake::CanAwardFinishedRace(Race)
                    ? (bTouchHUD ? TEXT("FINISHED - RESTART")
                                 : TEXT("FINISHED! PRESS T TO RACE AGAIN"))
                    : (bTouchHUD ? TEXT("INVALID FINISH")
                                 : TEXT("INVALID FINISH - PRESS T TO RETRY")),
                GEngine->GetSmallFont(), Scale);
            if (!FinishMessage.IsEmpty())
            {
                DrawText(FinishMessage, Accent, Left, StatusY,
                    GEngine->GetSmallFont(), Scale);
            }
        }
    }

    // Read-only instrument panel. Avoid the touch UI, menu, results and
    // compact windows entirely, and reserve a text lane rather than allowing
    // optional diagnostic strings to paint over the gauges.
    if (Instruments.Visible)
    {
        const float Gx = static_cast<float>(Instruments.Panel.X);
        const float Gy = static_cast<float>(Instruments.Panel.Y);
        const float S = static_cast<float>(Instruments.Scale);
        const float Gw = static_cast<float>(Instruments.Panel.Width);
        const float Gh = static_cast<float>(Instruments.Panel.Height);
        const FLinearColor Panel(0.018f, 0.034f, 0.062f, 0.82f);
        const FLinearColor Track(0.14f, 0.19f, 0.24f, 0.93f);
        const FLinearColor Gold(1.f, 0.73f, 0.17f, 1.f);
        const FLinearColor Mint(0.42f, 0.89f, 0.80f, 1.f);
        const FLinearColor Coral(1.f, 0.52f, 0.38f, 1.f);
        const FLinearColor Ink(0.95f, 0.96f, 1.f, 1.f);
        DrawRect(Panel, Gx, Gy, Gw, Gh);
        DrawRect(Gold, Gx, Gy, 4.f * S, Gh);
        DrawText(FString(TEXT("RACE / INSTRUMENTS")), Gold,
            Gx + 16.f * S, Gy + 8.f * S,
            GEngine->GetSmallFont(), 0.86f * S);
        const double DisplaySpeed = Mode->UsesMilesPerHour()
            ? Instruments.SpeedKmH * 0.621371
            : Instruments.SpeedKmH;
        const FString SpeedReadout = FString::Printf(
            Mode->UsesMilesPerHour()
                ? TEXT("%.0f mph") : TEXT("%.0f km/h"), DisplaySpeed);
        DrawText(SpeedReadout, Ink, Gx + 16.f * S, Gy + 30.f * S,
            GEngine->GetMediumFont(), 1.10f * S);

        // Native automatic gear *observation* shares the existing
        // right-hand gauge's speed row. Measure the actual proportional
        // fonts at their rendered scales so even a small desktop panel
        // keeps speed and shifting data in separate horizontal lanes.
        // Estimated RPM comes from the speed-based arcade transmission,
        // not a physical engine sensor or a gameplay controller.
        const latebrake::AutomaticTransmissionState DriveGear =
            Car->GetTransmissionReadout();
        if (DriveGear.Valid && DriveGear.Gear >= -1 &&
            DriveGear.Gear <= latebrake::AutomaticTransmission::ForwardGearCount &&
            DriveGear.Gear != 0 && DriveGear.EstimatedRpm >= 900 &&
            DriveGear.EstimatedRpm <= 7200 &&
            GEngine->GetMediumFont() && GEngine->GetSmallFont())
        {
            const FString GearShort = DriveGear.Gear < 0
                ? FString(TEXT("R"))
                : FString::Printf(TEXT("G%d"), DriveGear.Gear);
            const FString GearFull = DriveGear.Shifting
                ? GearShort + TEXT(" SHIFT")
                : FString::Printf(TEXT("%s  %d RPM EST"),
                    *GearShort, DriveGear.EstimatedRpm);
            const float GearFontScale = 0.83f * S;
            float SpeedWidth = 0.f;
            float SpeedHeight = 0.f;
            float ShortWidth = 0.f;
            float ShortHeight = 0.f;
            float FullWidth = 0.f;
            float FullHeight = 0.f;
            GetTextSize(SpeedReadout, SpeedWidth, SpeedHeight,
                GEngine->GetMediumFont(), 1.10f * S);
            GetTextSize(GearShort, ShortWidth, ShortHeight,
                GEngine->GetSmallFont(), GearFontScale);
            GetTextSize(GearFull, FullWidth, FullHeight,
                GEngine->GetSmallFont(), GearFontScale);
            const auto Badge = latebrake::CalculateHudInstrumentDriveBadge(
                Instruments.Panel, Instruments.Scale,
                static_cast<double>(SpeedWidth),
                static_cast<double>(ShortWidth),
                static_cast<double>(ShortHeight),
                static_cast<double>(FullWidth),
                static_cast<double>(FullHeight));
            if (Badge.Visible)
            {
                DrawRect(FLinearColor(0.08f, 0.16f, 0.22f, 0.96f),
                    static_cast<float>(Badge.X) - 5.f * S,
                    Gy + 29.f * S,
                    static_cast<float>(Badge.Width) + 10.f * S, 27.f * S);
                DrawText(Badge.ShowExtended ? GearFull : GearShort,
                    DriveGear.Shifting ? Gold : Mint,
                    static_cast<float>(Badge.X), Gy + 33.f * S,
                    GEngine->GetSmallFont(), GearFontScale);
            }
        }

        // Labeled percentage bars remain usable without color distinction.
        // Heat is an arcade estimate; chassis condition is derived solely
        // from current-session collision damage, not a safety rating.
        const auto DrawMeter = [&](const TCHAR* Label, double Fraction,
                                   float Row, const FLinearColor& Fill)
        {
            const float PosY = Gy + Row * S;
            // Anchor the measured percentage on the right even when
            // "ENGINE HEAT (ARCADE)" or "CHASSIS CONDITION" is longer
            // than the left part of a laptop-width instrument panel.
            const float FontScale = 0.83f * S;
            UFont* Font = GEngine->GetSmallFont();
            const FString Percentage =
                FString::Printf(TEXT("%.0f%%"), Fraction * 100.0);
            float PercentageWidth = 0.f;
            float PercentageHeight = 0.f;
            GetTextSize(Percentage, PercentageWidth, PercentageHeight,
                Font, FontScale);
            const auto MeterText = latebrake::CalculateHudInstrumentMeterText(
                Instruments.Panel, Instruments.Scale,
                static_cast<double>(PercentageWidth));
            if (MeterText.Valid)
            {
                const FString MeterName(Label);
                const FString Suffix(TEXT("..."));
                const auto Measure = [&](const FString& Value) -> double
                {
                    float MeasuredWidth = 0.f;
                    float MeasuredHeight = 0.f;
                    GetTextSize(Value, MeasuredWidth, MeasuredHeight,
                        Font, FontScale);
                    return static_cast<double>(MeasuredWidth);
                };
                const int32 Prefix = latebrake::ChooseHudTextPrefix(
                    MeterName.Len(), MeterText.LabelMaxWidth,
                    Measure(MeterName), Measure(Suffix),
                    [&](int32 Units) -> double
                    {
                        return Measure(MeterName.Left(Units) + Suffix);
                    });
                if (Prefix >= 0)
                {
                    const FString VisibleName =
                        Prefix == MeterName.Len() ? MeterName :
                        MeterName.Left(Prefix) + Suffix;
                    DrawText(VisibleName, Ink,
                        static_cast<float>(MeterText.LabelX), PosY,
                        Font, FontScale);
                }
                DrawText(Percentage, Ink,
                    static_cast<float>(MeterText.PercentX), PosY,
                    Font, FontScale);
            }
            const float BarX = Gx + 16.f * S;
            const float BarWidth = Gw - 32.f * S;
            const float BarY = PosY + 18.f * S;
            DrawRect(Track, BarX, BarY, BarWidth, 7.f * S);
            if (Fraction > 0.0)
            {
                DrawRect(Fill, BarX, BarY,
                    BarWidth * static_cast<float>(Fraction), 7.f * S);
            }
        };
        // An accepted-checkpoint count is progress, not distance or placement.
        // Read the SAME authoritative race object that drives LAP/GATE text;
        // never let a visual fill fraction grant timing, credit or a result.
        const latebrake::RaceGateProgressGauge GateGauge =
            latebrake::CalculateRaceGateProgressGauge(
                Race.GetCompletedLaps(), Race.GetNextCheckpoint(),
                Race.GetRequiredLaps(), Race.GetCheckpointCount(),
                Race.IsFinished());
        if (GateGauge.Valid)
        {
            const FString GateLabel = FString::Printf(TEXT("GATES %d/%d"),
                GateGauge.CreditedGates, GateGauge.TotalGates);
            DrawMeter(*GateLabel, GateGauge.Fraction, 64.f, Gold);
        }
        else
        {
            DrawText(TEXT("GATE STATUS UNAVAILABLE"), Ink,
                Gx + 16.f * S, Gy + 64.f * S,
                GEngine->GetSmallFont(), 0.83f * S);
        }
        // The charge bar alone does not tell a driver WHY boost is
        // unavailable. Classify an actual ArcadeNitroBoost snapshot:
        // no independent input state, cooldown clock or gameplay authority.
        // Do not claim "READY" from charge alone: throttle, held key and
        // service/handbrake gates still belong to the car's real Step().
        const bool bNitroDrivingEligible =
            Mode->IsCircuitReadyForGameplay() &&
            Mode->IsRestartPlacementReady() &&
            Mode->HasLocalPlayerDriver() &&
            Mode->IsRaceStartGreen() &&
            Car->IsRacePhysicsReady() &&
            !Mode->IsFocusLossGuardActive() &&
            !Mode->IsManualRacePauseActive() &&
            !UGameplayStatics::IsGamePaused(this);
        const latebrake::NitroHudReadout NitroState =
            latebrake::ReadNitroHud(Car->GetNitroBoost(),
                static_cast<double>(Car->GetForwardSpeedKmH()),
                bNitroDrivingEligible);
        FString NitroMeterName(TEXT("NITRO DATA N/A"));
        FLinearColor NitroMeterColor = Track;
        if (NitroState.Valid)
        {
            switch (NitroState.Phase)
            {
            case latebrake::NitroHudPhase::Active:
                NitroMeterName = TEXT("NITRO ACTIVE");
                NitroMeterColor = Gold;
                break;
            case latebrake::NitroHudPhase::Cooldown:
                NitroMeterName = FString::Printf(TEXT("NITRO COOL %.1fs"),
                    NitroState.CooldownSeconds);
                NitroMeterColor = Coral;
                break;
            case latebrake::NitroHudPhase::Overheated:
                NitroMeterName = TEXT("NITRO HOT");
                NitroMeterColor = Coral;
                break;
            case latebrake::NitroHudPhase::Empty:
                NitroMeterName = TEXT("NITRO EMPTY");
                NitroMeterColor = Coral;
                break;
            case latebrake::NitroHudPhase::BuildSpeed:
                NitroMeterName = TEXT("NITRO BUILD SPEED");
                NitroMeterColor = Mint;
                break;
            case latebrake::NitroHudPhase::Stored:
                NitroMeterName = TEXT("NITRO STORED");
                NitroMeterColor = Mint;
                break;
            default:
                NitroMeterName = TEXT("NITRO LOCKED");
                break;
            }
        }
        DrawMeter(*NitroMeterName, Instruments.NitroFraction, 99.f,
            NitroMeterColor);
        DrawMeter(TEXT("ENGINE HEAT (ARCADE)"),
            Instruments.EngineHeatFraction, 133.f, Coral);
        DrawMeter(TEXT("CHASSIS CONDITION"),
            Instruments.ChassisConditionFraction, 167.f, Gold);
    }

    DrawDriveCommandPanel(DriveCommandPanel,DriveCommandReview);

    // A deterministic footer no longer follows an unbounded telemetry Y.
    const float FooterY = VerticalPlan.Valid
        ? static_cast<float>(VerticalPlan.FooterY)
        : FMath::Max(0.f, Canvas->SizeY - 28.f * Scale);
#if PLATFORM_ANDROID
    (void)FooterY;
    // Draw exactly the same pixel rectangles that the touch dispatcher
    // hit-tests. Highlighted pads acknowledge actual held touch state.
    const latebrake::TouchControlLayout Pads =
        latebrake::CalculateTouchControlLayout(Canvas->SizeX, Canvas->SizeY);
    if (Pads.Valid)
    {
        const float LabelScale = FMath::Max(0.9f, Scale);
        const auto DrawPad = [&](const latebrake::TouchRect& Rect,
                                 const TCHAR* Label, bool bPressed)
        {
            DrawRect(bPressed
                ? FLinearColor(0.97f, 0.68f, 0.16f, 0.65f)
                : FLinearColor(0.11f, 0.18f, 0.25f, 0.52f),
                static_cast<float>(Rect.X), static_cast<float>(Rect.Y),
                static_cast<float>(Rect.Width), static_cast<float>(Rect.Height));
            DrawText(FString(Label), Primary,
                static_cast<float>(Rect.X + Rect.Width * 0.18),
                static_cast<float>(Rect.Y + Rect.Height * 0.35),
                GEngine->GetSmallFont(), LabelScale);
        };
        DrawPad(Pads.Steering, TEXT("STEER"), Car->IsTouchSteeringActive());
        DrawPad(Pads.Throttle, TEXT("GAS"), Car->IsTouchThrottleActive());
        DrawPad(Pads.Brake, TEXT("BRAKE"), Car->IsTouchBrakeActive());
        DrawPad(Pads.Pause, TEXT("PAUSE"),
            UGameplayStatics::IsGamePaused(this) || Mode->IsManualRacePauseActive());
        DrawPad(Pads.Restart, TEXT("RESTART"), false);
        DrawPad(Pads.Recover, TEXT("RECOVER"), false);
        // The screen and touch dispatcher use the exact same geometry.
        // Visibility is run-local; no official records or timing change.
        DrawPad(Pads.GhostView,
            Mode->IsBestLapGhostDisplayEnabled()
                ? TEXT("GHOST ON") : TEXT("GHOST OFF"), false);
        // The physical chassis PIT hold and this Android pad share the
        // same service authority. A touch is never interpreted as a tap
        // or a one-off repair command; a continuous original hold is
        // required by the portable finger-ownership and pit policies.
        const latebrake::RacePitService& MobilePit = Car->GetPitService();
        const latebrake::PitServiceGuidance PitGuidance =
            MobilePit.Guidance();
        const FString PitPadLabel =
            PitGuidance == latebrake::PitServiceGuidance::SlowDown
                ? FString(TEXT("PIT SLOW"))
            : PitGuidance == latebrake::PitServiceGuidance::ReleaseThrottle
                ? FString(TEXT("LIFT GAS"))
            : PitGuidance == latebrake::PitServiceGuidance::ReleaseNitro
                ? FString(TEXT("NO NITRO"))
            : PitGuidance == latebrake::PitServiceGuidance::SettleChassis
                ? FString(TEXT("SETTLE CAR"))
            : PitGuidance == latebrake::PitServiceGuidance::StopLimitReached
                ? FString(TEXT("PIT LIMIT"))
            : PitGuidance == latebrake::PitServiceGuidance::NoMaintenance
                ? FString(TEXT("PIT OK"))
            : Car->IsTouchPitHeld() && MobilePit.IsInBay() &&
              MobilePit.IsArmed() &&
              PitGuidance == latebrake::PitServiceGuidance::Servicing
                ? FString::Printf(TEXT("PIT %.0f%%"),
                    MobilePit.ProgressFraction() * 100.0)
                : FString(TEXT("PIT HOLD"));
        DrawPad(Pads.PitService, *PitPadLabel, Car->IsTouchPitHeld());
        DrawPad(Pads.CareerNext, TEXT("NEXT"), false);
        DrawPad(Pads.CareerStart, TEXT("CAREER"), false);
        // MenuBrowse has a disjoint reserved hit rectangle. Reuse it as
        // CAM in racing without moving the existing safety/control pads.
        // Visible numbered selection even when phone HUD is compact.
        const int32 ViewNumber =
            latebrake::CameraViewNumber(Car->GetCameraView());
        const TCHAR* CameraPadLabel =
            ViewNumber == 2 ? TEXT("CAM 2") :
            ViewNumber == 3 ? TEXT("CAM 3") :
            ViewNumber == 4 ? TEXT("CAM 4") : TEXT("CAM 1");
        DrawPad(Pads.MenuBrowse, CameraPadLabel, false);
    }
#else
    const float FooterScale = Scale * (bCompact ? 0.90f : 0.78f);
    const FString FooterMessage = FitHudText(
        bCompact
            ? TEXT("W/S GAS  A/D STEER  SPACE BRAKE  T RESTART")
            : TEXT("W/S DRIVE  A/D STEER  SPACE BRAKE  R RECOVER  T RESTART  C CAMERA  1/2 HANDLING  3/4 QUICK  N/M CAREER  Q/E GARAGE  U/I TUNING"),
        GEngine->GetSmallFont(), FooterScale);
    if (!FooterMessage.IsEmpty())
    {
        DrawText(FooterMessage, Primary, Left, FooterY,
            GEngine->GetSmallFont(), FooterScale);
    }
#endif
}
