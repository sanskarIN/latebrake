#include "PhysicalRaceTelemetryTestFixtures.h"

#include <cstddef>
#include <cstdint>
#include <iostream>

using namespace latebrake::racecraft::telemetry;
using namespace latebrake::racecraft::telemetry::test;

static void DeterministicFrameDigest()
{
    const auto frame = MakeFrame();
    const auto first = DigestFrame(frame);
    const auto second = DigestFrame(frame);
    Require(first != 0,
            "valid physical frame has nonzero evidence digest");
    Require(first == second,
            "same source frame hashes deterministically");

    auto changed = frame;
    changed.Cars[0].PositionCm.X += 1.0;
    changed.Cars[0].TrackDistanceCm += 1.0;
    const auto changedDigest = DigestFrame(changed);
    Require(changedDigest != 0 && changedDigest != first,
            "one-centimeter source change changes digest");

    changed = frame;
    changed.Cars[3].Throttle = 0.61;
    Require(DigestFrame(changed) != first,
            "control evidence participates in frame digest");

    changed = frame;
    changed.Cars[4].SensorConfidence = 0.95;
    Require(DigestFrame(changed) != first,
            "sensor confidence participates in frame digest");

    changed = frame;
    changed.EngineCommandIssuedByObserver = true;
    Require(DigestFrame(changed) == 0,
            "observer-controlled frame cannot receive evidence digest");

    changed = frame;
    changed.OfficialRaceResultModifiedByObserver = true;
    Require(DigestFrame(changed) == 0,
            "observer-modified official result invalidates evidence digest");
}

static void ReceiptChainDeterminism()
{
    auto frame = MakeFrame();
    const auto first = BuildFrameReceipt(frame, 0);
    Require(first.Valid && first.ObserverReadOnly,
            "first frame receipt is valid and read-only");
    Require(first.PreviousDigest == 0,
            "first receipt starts explicit zero chain");
    Require(first.ChainDigest != first.Digest,
            "chain digest is domain-separated from frame digest");
    Require(first.Roster == ActorRoster(frame),
            "receipt binds complete physical roster");

    Advance(frame);
    const auto second = BuildFrameReceipt(frame, first.ChainDigest);
    Require(second.Valid,
            "second frame receipt valid");
    Require(second.PreviousDigest == first.ChainDigest,
            "second receipt links exact prior chain digest");
    Require(second.Frame == first.Frame + 1,
            "receipt frame sequence matches engine sequence");
    Require(second.ChainDigest != first.ChainDigest,
            "new source frame advances evidence chain");

    const auto repeat = BuildFrameReceipt(frame, first.ChainDigest);
    Require(repeat.Valid && repeat.ChainDigest == second.ChainDigest,
            "same source and prior digest reproduce chain exactly");
    const auto wrongParent = BuildFrameReceipt(frame, first.ChainDigest + 1);
    Require(wrongParent.Valid && wrongParent.ChainDigest != second.ChainDigest,
            "chain digest binds its predecessor");
}

static void ManifestWholeWindow()
{
    auto history = BuildStableHistory(32);
    const auto window = history.WholeWindow();
    const auto manifest = BuildEvidenceManifest(history, window);
    Require(manifest.Valid,
            "stable source produces evidence manifest");
    Require(manifest.FrameCount == 32,
            "manifest counts every physical source frame");
    Require(manifest.FirstFrame == 100 && manifest.LastFrame == 131,
            "manifest stores bounded source frame range");
    Require(manifest.ContinuousFrames,
            "manifest certifies continuous source frames");
    Require(manifest.StableRoster,
            "manifest certifies stable six-car roster");
    Require(manifest.ObserverReadOnly,
            "manifest source remains observer-only");
    Require(manifest.FirstFrameDigest != 0 &&
            manifest.LastFrameDigest != 0 &&
            manifest.ChainDigest != 0 &&
            manifest.ContentDigest != 0,
            "manifest has complete deterministic evidence digests");
    Require(manifest.DurationSeconds > 3.0,
            "manifest retains measured physical duration");

    const auto again = BuildEvidenceManifest(history, window);
    Require(EvidenceManifestsEqual(manifest, again),
            "repeat evidence pass produces identical manifest");
}

static void ManifestSubwindowsAndChunks()
{
    auto history = BuildStableHistory(40);
    const auto firstWindow = history.WindowByIndices(0, 9);
    const auto middleWindow = history.WindowByIndices(10, 19);
    const auto lastWindow = history.WindowByIndices(30, 39);
    Require(firstWindow.Valid && middleWindow.Valid && lastWindow.Valid,
            "evidence subwindows valid");

    const auto firstManifest = BuildEvidenceManifest(history, firstWindow);
    const auto middleManifest = BuildEvidenceManifest(history, middleWindow);
    const auto lastManifest = BuildEvidenceManifest(history, lastWindow);
    Require(firstManifest.Valid && middleManifest.Valid && lastManifest.Valid,
            "all evidence subwindow manifests valid");
    Require(firstManifest.ContentDigest != middleManifest.ContentDigest &&
            middleManifest.ContentDigest != lastManifest.ContentDigest,
            "different source ranges have distinct content digests");
    Require(firstManifest.Roster == middleManifest.Roster &&
            middleManifest.Roster == lastManifest.Roster,
            "subwindow evidence retains same authenticated roster");

    const auto firstChunk = DigestEvidenceChunk(history, firstWindow);
    const auto middleChunk = DigestEvidenceChunk(history, middleWindow);
    const auto lastChunk = DigestEvidenceChunk(history, lastWindow);
    Require(firstChunk.Valid && middleChunk.Valid && lastChunk.Valid,
            "evidence chunks digest valid ranges");
    Require(firstChunk.FrameCount == 10 && middleChunk.FrameCount == 10 &&
            lastChunk.FrameCount == 10,
            "chunk frame counts match selected windows");
    Require(firstChunk.Digest != middleChunk.Digest &&
            middleChunk.Digest != lastChunk.Digest,
            "chunk digest distinguishes physical ranges");
}

static void EvidenceMutationDetection()
{
    auto baseline = BuildStableHistory(20);
    auto changed = baseline;
    const auto baselineManifest = BuildEvidenceManifest(
        baseline, baseline.WholeWindow());
    Require(baselineManifest.Valid,
            "baseline mutation manifest valid");

    // A separately built history with one changed-but-still-valid control
    // sample must produce different deterministic evidence.
    PhysicalRaceTelemetryHistory modified;
    Require(modified.Configure({}),
            "modified evidence history configures");
    auto frame = MakeFrame();
    Require(modified.Append(frame) == HistoryFault::None,
            "modified history first frame accepted");
    for (int tick = 1; tick < 20; ++tick)
    {
        Advance(frame);
        if (tick == 10)
        {
            frame.Cars[2].Throttle = 0.55;
        }
        Require(modified.Append(frame) == HistoryFault::None,
                "modified evidence source remains valid");
    }
    const auto changedManifest = BuildEvidenceManifest(
        modified, modified.WholeWindow());
    Require(changedManifest.Valid,
            "modified source manifest valid");
    Require(!EvidenceManifestsEqual(baselineManifest, changedManifest),
            "one source-field mutation changes manifest identity");
    Require(baselineManifest.ContentDigest != changedManifest.ContentDigest,
            "content digest detects changed source field");
    Require(baselineManifest.ChainDigest != changedManifest.ChainDigest,
            "chained digest detects changed source field");
    (void)changed;
}

static void ReplayManualBookmarks()
{
    auto history = BuildStableHistory(25);
    PhysicalRaceReplayTimeline replay;
    Require(replay.Bind(history),
            "replay timeline binds stable history identity");
    const auto* tenth = history.OldestFirst(10);
    const auto* twentieth = history.OldestFirst(20);
    Require(tenth && twentieth,
            "bookmark source frames exist");
    Require(replay.AddManualObservation(
                history,
                tenth->Source.Cars.front().Identity.Frame,
                0,
                1),
            "manual replay bookmark binds exact source frame");
    Require(replay.AddManualObservation(
                history,
                twentieth->Source.Cars.front().Identity.Frame,
                2,
                3),
            "second manual bookmark binds exact source frame");
    Require(replay.Size() == 2,
            "replay timeline stores both manual observations");
    const auto* first = replay.OldestFirst(0);
    const auto* second = replay.OldestFirst(1);
    Require(first && second && first->Valid && second->Valid,
            "manual replay bookmarks valid");
    Require(first->ClockSeconds < second->ClockSeconds,
            "bookmarks sort by physical source clock");
    Require(first->SourceDigest == DigestFrame(tenth->Source),
            "bookmark binds deterministic source digest");
    Require(first->OfficialRaceStateUntouched &&
            first->VehicleControlUntouched,
            "bookmark cannot mutate official race state or controls");
}

static void ReplaySeekInterpolation()
{
    auto history = BuildStableHistory(30);
    PhysicalRaceReplayTimeline replay;
    Require(replay.Bind(history),
            "seek replay binds history");
    const auto* source = history.OldestFirst(12);
    Require(source,
            "seek source frame exists");
    Require(replay.AddManualObservation(
                history,
                source->Source.Cars.front().Identity.Frame,
                0,
                1),
            "seek source bookmark added");
    const auto* next = history.OldestFirst(13);
    Require(next,
            "seek next frame exists");
    const double midClock = 0.5 * (
        source->Source.PhysicsClockSeconds + next->Source.PhysicsClockSeconds);
    const auto seek = replay.Seek(history, midClock);
    Require(seek.Valid && seek.Sample.Valid,
            "replay seek interpolates inside qualified frame interval");
    Require(seek.Sample.Interpolated,
            "mid-clock replay sample reports interpolation");
    Require(seek.Sample.EarlierFrame ==
            source->Source.Cars.front().Identity.Frame,
            "seek records earlier source frame");
    Require(seek.Sample.LaterFrame ==
            next->Source.Cars.front().Identity.Frame,
            "seek records later source frame");
    Require(seek.PreviousBookmark.has_value() &&
            seek.PreviousBookmark->Valid,
            "seek resolves previous replay bookmark");
    Require(seek.DistanceFromPreviousBookmarkSeconds >= 0.0,
            "seek bookmark distance nonnegative");
}

static void ReplayIncidentImport()
{
    PhysicalRaceTelemetryHistory history;
    PhysicalRaceIncidentAnalyzer incidents;
    Require(history.Configure({}) && incidents.Configure({}),
            "incident replay dependencies configure");
    auto frame = MakeNearMissFrame();
    Require(history.Append(frame) == HistoryFault::None &&
            incidents.Observe(frame) == IncidentFault::None,
            "near-miss replay baseline accepted");
    for (int tick = 0; tick < 5; ++tick)
    {
        Advance(frame);
        Require(history.Append(frame) == HistoryFault::None &&
                incidents.Observe(frame) == IncidentFault::None,
                "near-miss replay continuation accepted");
    }
    Require(incidents.Size() >= 1,
            "incident analyzer produced replay event");
    PhysicalRaceReplayTimeline replay;
    Require(replay.Bind(history),
            "incident replay binds history");
    Require(replay.ImportIncidents(history, incidents),
            "incident replay imports source-bound begin events");
    Require(replay.Size() >= 1,
            "incident replay contains at least one bookmark");
    for (std::size_t index = 0; index < replay.Size(); ++index)
    {
        const auto* bookmark = replay.OldestFirst(index);
        Require(bookmark && bookmark->Valid,
                "imported incident bookmark valid");
        Require(bookmark->SourceDigest != 0,
                "imported incident bookmark binds source digest");
        Require(bookmark->OfficialRaceStateUntouched &&
                bookmark->VehicleControlUntouched,
                "incident replay remains read-only");
    }
}

static void ReplayCompatibilityGuards()
{
    auto firstHistory = BuildStableHistory(16);
    PhysicalRaceReplayTimeline replay;
    Require(replay.Bind(firstHistory),
            "compatibility baseline binds");
    const auto* source = firstHistory.OldestFirst(5);
    Require(source && replay.AddManualObservation(
                firstHistory,
                source->Source.Cars.front().Identity.Frame),
            "compatibility baseline bookmark added");

    PhysicalRaceTelemetryHistory other;
    Require(other.Configure({}),
            "different-session history configures");
    auto frame = MakeFrame();
    ChangeSession(frame, 100);
    Require(other.Append(frame) == HistoryFault::None,
            "different session baseline accepted");
    for (int tick = 1; tick < 16; ++tick)
    {
        Advance(frame);
        Require(other.Append(frame) == HistoryFault::None,
                "different session frame accepted");
    }
    Require(!replay.AddManualObservation(other, 105),
            "timeline refuses different session identity");
    Require(!replay.Seek(other, 11.0).Valid,
            "timeline refuses seek against different session");
    Require(!replay.AddManualObservation(firstHistory, 999999),
            "timeline refuses nonexistent source frame");
    Require(!replay.Seek(firstHistory, 1.0).Valid,
            "timeline refuses out-of-range source clock");
}

int main()
{
    DeterministicFrameDigest();
    ReceiptChainDeterminism();
    ManifestWholeWindow();
    ManifestSubwindowsAndChunks();
    EvidenceMutationDetection();
    ReplayManualBookmarks();
    ReplaySeekInterpolation();
    ReplayIncidentImport();
    ReplayCompatibilityGuards();
    std::cout << "PhysicalRaceEvidenceReplay OK\n";
}
