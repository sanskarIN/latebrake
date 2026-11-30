#include "PhysicalRaceTelemetryTestFixtures.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>

using namespace latebrake::racecraft::telemetry;
using namespace latebrake::racecraft::telemetry::test;

static void IncidentSettingsValidation()
{
    IncidentSettings settings;
    Require(ValidIncidentSettings(settings),
            "default incident settings are valid");
    auto invalid = settings;
    invalid.CriticalOverlapDepthCm = 0.0;
    Require(!ValidIncidentSettings(invalid),
            "incident overlap threshold must be positive");
    invalid = settings;
    invalid.HighOverlapDepthCm = settings.CriticalOverlapDepthCm + 1.0;
    Require(!ValidIncidentSettings(invalid),
            "high overlap threshold cannot exceed critical threshold");
    invalid = settings;
    invalid.HighTimeToContactSeconds =
        settings.CriticalTimeToContactSeconds * 0.5;
    Require(!ValidIncidentSettings(invalid),
            "incident TTC severity thresholds remain ordered");
    invalid = settings;
    invalid.MinimumEpisodeSeconds = -0.1;
    Require(!ValidIncidentSettings(invalid),
            "negative incident episode duration is rejected");
}

static void ContactEpisodeLifecycle()
{
    auto frame = MakeContactFrame();
    PhysicalRaceIncidentAnalyzer analyzer;
    Require(analyzer.Configure({}),
            "contact analyzer configures");
    Require(analyzer.Observe(frame) == IncidentFault::None,
            "first physical contact frame is accepted");
    Require(analyzer.HasActiveContact(0, 1),
            "measured overlap activates contact episode");
    Require(analyzer.Size() >= 1,
            "contact begin creates replay event");
    const auto initial = analyzer.Snapshot();
    Require(initial.ContactsBegan >= 1,
            "contact begin increments contact summary");
    Require(initial.AcceptedFrames == 1,
            "contact analyzer counts source frame once");
    Require(initial.OfficialRaceControlUntouched,
            "incident observer never issues official race control");
    Require(initial.VehicleControlsUntouched,
            "incident observer never modifies vehicle control");

    Advance(frame);
    frame.Cars[0].PositionCm.Y = -160.0;
    frame.Cars[1].PositionCm.Y = 160.0;
    frame.Cars[0].TrackLateralOffsetCm = -160.0;
    frame.Cars[1].TrackLateralOffsetCm = 160.0;
    Require(analyzer.Observe(frame) == IncidentFault::None,
            "continuous separating frame is accepted");
    Require(!analyzer.HasActiveContact(0, 1),
            "physical separation ends active contact");
    const auto separated = analyzer.Snapshot();
    Require(separated.ContactsEnded >= 1,
            "contact end is recorded after measured separation");
    Require(separated.AcceptedFrames == 2,
            "contact lifecycle uses two distinct source frames");

    bool sawBegin = false;
    bool sawEnd = false;
    for (std::size_t index = 0; index < analyzer.Size(); ++index)
    {
        const auto* event = analyzer.OldestFirst(index);
        Require(event != nullptr && event->Valid,
                "incident event ring exposes only valid records");
        Require(!event->ObserverIssuedPenalty,
                "incident event never issues penalty");
        Require(!event->ObserverChangedClassification,
                "incident event never changes classification");
        Require(!event->ObserverChangedVehicleControl,
                "incident event never changes control");
        sawBegin = sawBegin || event->Kind == IncidentKind::ContactBegan;
        sawEnd = sawEnd || event->Kind == IncidentKind::ContactEnded;
    }
    Require(sawBegin && sawEnd,
            "contact lifecycle contains begin and end bookmarks");
}

static void NearMissFollowingAndSideBySideEpisodes()
{
    {
        auto frame = MakeNearMissFrame();
        PhysicalRaceIncidentAnalyzer analyzer;
        Require(analyzer.Configure({}),
                "near-miss analyzer configures");
        Require(analyzer.Observe(frame) == IncidentFault::None,
                "near-miss frame accepted");
        Require(analyzer.HasActiveNearMiss(0, 1),
                "bounded physical clearance activates near miss");
        const auto summary = analyzer.Snapshot();
        Require(summary.NearMissesBegan >= 1,
                "near-miss begin counted");
        Require(summary.ContactsBegan == 0,
                "near miss does not impersonate collision");
    }
    {
        auto frame = MakeFollowingRiskFrame();
        PhysicalRaceIncidentAnalyzer analyzer;
        Require(analyzer.Configure({}),
                "following-risk analyzer configures");
        Require(analyzer.Observe(frame) == IncidentFault::None,
                "following-risk frame accepted");
        Require(analyzer.HasActiveFollowingRisk(0, 1),
                "closing gap activates following-risk episode");
        const auto summary = analyzer.Snapshot();
        Require(summary.FollowingRisksBegan >= 1,
                "following-risk begin counted");
        Require(summary.ContactsBegan == 0,
                "following risk remains diagnostic rather than collision");
    }
    {
        auto frame = MakeSideBySideFrame();
        PhysicalRaceIncidentAnalyzer analyzer;
        Require(analyzer.Configure({}),
                "side-by-side analyzer configures");
        Require(analyzer.Observe(frame) == IncidentFault::None,
                "side-by-side frame accepted");
        const auto summary = analyzer.Snapshot();
        Require(summary.SideBySideBegan >= 1,
                "side-by-side episode is observed");
        Require(summary.OfficialRaceControlUntouched &&
                summary.VehicleControlsUntouched,
                "side-by-side observer remains read-only");
    }
}

static void IncidentContinuityAndIdentityGuards()
{
    auto frame = MakeNearMissFrame();
    PhysicalRaceIncidentAnalyzer analyzer;
    Require(analyzer.Configure({}),
            "continuity analyzer configures");
    Require(analyzer.Observe(frame) == IncidentFault::None,
            "continuity baseline accepted");
    Require(analyzer.Observe(frame) == IncidentFault::StaleFrame,
            "replayed source frame cannot duplicate incident");
    auto missing = frame;
    Advance(missing);
    Advance(missing);
    Require(analyzer.Observe(missing) == IncidentFault::MissingFrame,
            "missing engine frame breaks incident continuity");

    analyzer.Reset();
    frame = MakeNearMissFrame();
    Require(analyzer.Observe(frame) == IncidentFault::None,
            "reset analyzer accepts fresh baseline");
    Advance(frame);
    ChangeRoster(frame, 4);
    Require(analyzer.Observe(frame) == IncidentFault::ChangedRoster,
            "roster replacement revokes incident identity");
    Require(analyzer.Snapshot().RosterResets == 1,
            "roster reset is counted explicitly");

    analyzer.Reset();
    frame = MakeNearMissFrame();
    Require(analyzer.Observe(frame) == IncidentFault::None,
            "epoch baseline accepted");
    Advance(frame);
    ChangeSession(frame);
    Require(analyzer.Observe(frame) == IncidentFault::None,
            "new session starts a new incident epoch");
    Require(analyzer.Snapshot().EpochResets == 1,
            "session epoch reset is reported");
}

static void PassSettingsValidation()
{
    PassSettings settings;
    Require(ValidPassSettings(settings),
            "default pass settings valid");
    auto invalid = settings;
    invalid.MaximumAttemptDistanceCm = 0.0;
    Require(!ValidPassSettings(invalid),
            "pass attempt distance must be positive");
    invalid = settings;
    invalid.AbortSeparationCm = settings.MaximumAttemptDistanceCm - 1.0;
    Require(!ValidPassSettings(invalid),
            "pass abort distance cannot be inside start distance");
    invalid = settings;
    invalid.MinimumClosingSpeedCmS = 0.0;
    Require(!ValidPassSettings(invalid),
            "pass requires positive closing speed");
    invalid = settings;
    invalid.MinimumProgressDeltaCm = -1.0;
    Require(!ValidPassSettings(invalid),
            "negative pass progress is rejected");
}

static Frame MakePassStartFrame()
{
    auto frame = MakeFrame();
    KeepOtherCarsFar(frame, 0, 1);
    SetPair(frame,
            0,
            1,
            0.0,
            -180.0,
            950.0,
            180.0,
            3900.0,
            2600.0);
    return frame;
}

static void CompletedPhysicalPass()
{
    auto frame = MakePassStartFrame();
    PhysicalRacePassAnalyzer passes;
    Require(passes.Configure({}, {}),
            "pass analyzer configures");
    Require(passes.Observe(frame),
            "pass closing baseline accepted");
    Require(passes.StageFor(0, 1) == PassStage::Closing,
            "faster trailing car starts closing pass attempt");
    Require(passes.Snapshot().Attempts == 1,
            "pass attempt counted once");
    Require(passes.Snapshot().AttemptsByCar[0] == 1,
            "trailing faster slot owns pass attempt");

    bool sawSideBySide = false;
    bool sawClearing = false;
    bool completed = false;
    for (int tick = 0; tick < 20; ++tick)
    {
        Advance(frame);
        Require(passes.Observe(frame),
                "continuous physical pass frame accepted");
        const auto stage = passes.StageFor(0, 1);
        sawSideBySide = sawSideBySide || stage == PassStage::SideBySide;
        sawClearing = sawClearing || stage == PassStage::Clearing;
        completed = passes.Snapshot().CompletedPasses == 1;
        if (completed)
        {
            break;
        }
    }
    Require(sawSideBySide,
            "pass must physically become side-by-side");
    Require(sawClearing,
            "pass must clear defender before completion");
    Require(completed,
            "physical overtake completes after measured clearance");
    const auto summary = passes.Snapshot();
    Require(summary.CompletedPasses == 1 &&
            summary.PassesByCar[0] == 1 &&
            summary.PassedByCar[1] == 1,
            "completed pass statistics attribute both cars once");
    Require(summary.SideBySideEpisodes == 1,
            "single pass has one side-by-side episode");
    Require(summary.VehicleControlsUntouched &&
            summary.OfficialClassificationUntouched,
            "pass analyzer remains observer-only");

    bool attempt = false;
    bool side = false;
    bool finish = false;
    for (std::size_t index = 0; index < passes.Size(); ++index)
    {
        const auto* event = passes.OldestFirst(index);
        Require(event != nullptr && event->Valid,
                "pass ring exposes valid event");
        Require(!event->ObserverChangedThrottle &&
                !event->ObserverChangedBrake &&
                !event->ObserverChangedSteering,
                "pass event never drives car");
        Require(!event->OfficialPositionAwarded,
                "observed pass never awards official position");
        attempt = attempt || event->Kind == PassEventKind::AttemptBegan;
        side = side || event->Kind == PassEventKind::SideBySideEstablished;
        finish = finish || event->Kind == PassEventKind::PassCompleted;
    }
    Require(attempt && side && finish,
            "completed pass retains all physical stages");
}

static void AbortedPassAndRosterReset()
{
    auto frame = MakePassStartFrame();
    PhysicalRacePassAnalyzer passes;
    Require(passes.Configure({}, {}) && passes.Observe(frame),
            "abort scenario begins valid pass");
    for (int tick = 0; tick < 7 && passes.Snapshot().AbortedAttempts == 0; ++tick)
    {
        Advance(frame);
        frame.Cars[0].PositionCm.Y -= 150.0;
        frame.Cars[0].TrackLateralOffsetCm -= 150.0;
        Require(passes.Observe(frame),
                "bounded lateral departure frame accepted");
    }
    Require(passes.Snapshot().AbortedAttempts >= 1,
            "leaving pass corridor aborts attempt");
    Require(passes.StageFor(0, 1) == PassStage::Idle,
            "aborted pass returns pair to idle");

    passes.Reset();
    frame = MakePassStartFrame();
    Require(passes.Observe(frame),
            "roster guard baseline accepted");
    Advance(frame);
    ChangeRoster(frame, 1);
    Require(!passes.Observe(frame),
            "changed actor roster invalidates pass continuity");
    Require(passes.StageFor(0, 1) == PassStage::Idle,
            "roster change clears stale pass attempt");
}

static void PackSnapshotStructure()
{
    const auto frame = MakePackFrame();
    const auto reviewed = ReviewFrame(frame);
    Require(reviewed.Valid,
            "pack fixture is valid physical telemetry");
    const auto snapshot = AnalyzePackSnapshot(reviewed);
    Require(snapshot.Valid,
            "pack snapshot analyzes six physical cars");
    Require(snapshot.GroupCount == 3,
            "fixture resolves two multi-car packs and isolated tail");
    Require(snapshot.LargestGroup == 3,
            "front three cars form largest pack");
    Require(snapshot.GroupForSlot[0] == snapshot.GroupForSlot[1] &&
            snapshot.GroupForSlot[1] == snapshot.GroupForSlot[2],
            "front trio maps to same pack group");
    Require(snapshot.GroupForSlot[3] == snapshot.GroupForSlot[4],
            "middle pair maps to same pack group");
    Require(snapshot.GroupForSlot[5] != snapshot.GroupForSlot[4],
            "isolated sixth car remains separate");
    Require(snapshot.FleetSpanCm > 10000.0,
            "pack snapshot reports physical leader-tail span");
}

static void PackTransitionsAndWindow()
{
    PhysicalRaceTelemetryHistory history;
    Require(history.Configure({}),
            "pack history configures");
    auto frame = MakePackFrame();
    Require(history.Append(frame) == HistoryFault::None,
            "pack baseline accepted");
    auto first = AnalyzePackSnapshot(*history.NewestFirst(0));
    Require(first.Valid,
            "first pack snapshot valid");

    for (int tick = 0; tick < 12; ++tick)
    {
        Advance(frame);
        Require(history.Append(frame) == HistoryFault::None,
                "pack trend frame accepted");
    }
    const auto last = AnalyzePackSnapshot(*history.NewestFirst(0));
    Require(last.Valid,
            "last pack snapshot valid");
    const auto transition = ComparePackSnapshots(first, last);
    Require(transition.Valid,
            "pack membership comparison valid");
    const auto stats = AnalyzePackWindow(history, history.WholeWindow());
    Require(stats.Valid && stats.Frames == history.Size(),
            "pack window summarizes every source frame");
    Require(stats.MeanGroups >= 1.0 && stats.MeanLargestGroup >= 1.0,
            "pack window retains bounded group statistics");
    Require(stats.MaximumFleetSpanCm >= stats.MeanFleetSpanCm,
            "pack span maximum is not below mean");
}

static void ObservedOrderSnapshotSafety()
{
    auto frame = MakeFrame();
    const auto reviewed = ReviewFrame(frame);
    const auto order = AnalyzeObservedOrder(reviewed);
    Require(order.Valid,
            "physical order snapshot is valid");
    Require(order.PositionForSlot[1] == 1,
            "furthest physical progress leads observed order");
    Require(order.PositionForSlot[0] == 2,
            "second physical progress receives observed second");
    Require(order.SlotForPosition[0] == 1,
            "position-to-slot map is reciprocal");
    Require(order.ByPosition[0].Actor == frame.Cars[1].Identity.Actor,
            "observed leader keeps original actor identity");
    Require(!order.OfficialClassificationIssued &&
            !order.VehicleControlModified,
            "observed order is never official classification or control");

    OrderSettings invalid;
    invalid.CloseBattleGapCm = invalid.BattleGapCm + 1.0;
    Require(!ValidOrderSettings(invalid),
            "order close-battle threshold stays inside battle threshold");
    Require(!AnalyzeObservedOrder(reviewed, invalid).Valid,
            "invalid order settings cannot produce snapshot");
}

static void ObservedOrderChanges()
{
    auto frame = MakeFrame();
    auto earlier = AnalyzeObservedOrder(ReviewFrame(frame));
    Require(earlier.Valid,
            "earlier order snapshot valid");

    // Slot 0 is 1800 cm behind slot 1 but 300 cm/s faster. A long series of
    // verified frames eventually produces a genuine physical swap without
    // inventing an official scoring position.
    frame.Cars[0].VelocityCmS.X = 5000.0;
    frame.Cars[1].VelocityCmS.X = 2600.0;
    for (int tick = 0; tick < 10; ++tick)
    {
        Advance(frame);
    }
    const auto later = AnalyzeObservedOrder(ReviewFrame(frame));
    Require(later.Valid,
            "later order snapshot valid");
    const auto change = CompareObservedOrder(earlier, later);
    Require(change.Valid && change.SameRoster,
            "same physical roster permits observed-order comparison");
    Require(change.ChangedSlots >= 2,
            "physical progress swap changes at least two slots");
    Require(change.GainerSlot >= 0 && change.LoserSlot >= 0,
            "observed-order change identifies gain and loss");
    Require(change.OfficialClassificationUntouched,
            "observed order transition never awards a race position");

    auto changed = later;
    changed.ByPosition[0].Actor += 999;
    Require(!CompareObservedOrder(earlier, changed).Valid,
            "actor replacement invalidates order transition");
}

static void ObservedOrderWindowStatistics()
{
    PhysicalRaceTelemetryHistory history;
    Require(history.Configure({}),
            "order history configures");
    auto frame = MakeFrame();
    frame.Cars[0].VelocityCmS.X = 4800.0;
    frame.Cars[1].VelocityCmS.X = 2600.0;
    Require(history.Append(frame) == HistoryFault::None,
            "order history baseline accepted");
    for (int tick = 0; tick < 18; ++tick)
    {
        Advance(frame);
        Require(history.Append(frame) == HistoryFault::None,
                "order history frame accepted");
    }
    const auto stats = AnalyzeObservedOrderWindow(history, history.WholeWindow());
    Require(stats.Valid,
            "observed order window summarizes physical frames");
    Require(stats.Frames == history.Size(),
            "order window frame count matches history");
    Require(stats.Transitions >= 1,
            "physical overtake creates observed-order transition");
    Require(stats.NetPositionChange[0] > 0,
            "faster slot gains observed positions");
    Require(stats.NetPositionChange[1] < 0,
            "passed slot loses observed position");
    Require(stats.FramesInTopThree[0] > 0,
            "order window tracks top-three presence");
    Require(stats.MaximumLeaderToTailSpanCm >=
            stats.MeanLeaderToTailSpanCm,
            "leader-tail maximum is bounded above mean");
    Require(stats.OfficialClassificationUntouched &&
            stats.VehicleControlsUntouched,
            "order window remains read-only");
}

int main()
{
    IncidentSettingsValidation();
    ContactEpisodeLifecycle();
    NearMissFollowingAndSideBySideEpisodes();
    IncidentContinuityAndIdentityGuards();
    PassSettingsValidation();
    CompletedPhysicalPass();
    AbortedPassAndRosterReset();
    PackSnapshotStructure();
    PackTransitionsAndWindow();
    ObservedOrderSnapshotSafety();
    ObservedOrderChanges();
    ObservedOrderWindowStatistics();
    std::cout << "PhysicalRaceIncidentPassPackOrder OK\n";
}
