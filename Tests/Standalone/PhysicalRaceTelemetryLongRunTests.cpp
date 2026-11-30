#include "PhysicalRaceTelemetryTestFixtures.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>

using namespace latebrake::racecraft::telemetry;
using namespace latebrake::racecraft::telemetry::test;

static PhysicalRaceTelemetryHistory BuildLongHistory(int frames)
{
    Require(frames >= 2,
            "long history requires at least two frames");
    PhysicalRaceTelemetryHistory history;
    Require(history.Configure({}),
            "long history configures");
    auto frame = MakeFrame();
    Require(history.Append(frame) == HistoryFault::None,
            "long history baseline accepted");
    for (int tick = 1; tick < frames; ++tick)
    {
        SetSmoothControls(frame, static_cast<double>(tick) * 0.07);
        Advance(frame);
        Require(history.Append(frame) == HistoryFault::None,
                "long history continuous frame accepted");
    }
    return history;
}

static void HistoryCapacityWrap()
{
    constexpr int TotalFrames = 700;
    auto history = BuildLongHistory(TotalFrames);
    Require(history.Accepted() == TotalFrames,
            "history counts all accepted long-run frames");
    Require(history.Rejected() == 0,
            "clean long run has no rejected frames");
    Require(history.Size() == TelemetryHistoryCapacity,
            "history remains bounded at fixed ring capacity");
    Require(!history.Empty(),
            "wrapped history remains nonempty");

    const auto* oldest = history.OldestFirst(0);
    const auto* newest = history.NewestFirst(0);
    Require(oldest && newest,
            "wrapped history exposes oldest and newest frames");
    const std::uint64_t expectedNewest = 100u + TotalFrames - 1u;
    const std::uint64_t expectedOldest =
        expectedNewest - TelemetryHistoryCapacity + 1u;
    Require(newest->Source.Cars.front().Identity.Frame == expectedNewest,
            "wrapped history keeps latest engine frame");
    Require(oldest->Source.Cars.front().Identity.Frame == expectedOldest,
            "wrapped history evicts exactly oldest excess frames");
    Require(history.FindFrame(expectedOldest) == oldest,
            "wrapped history finds retained oldest frame");
    Require(history.FindFrame(expectedNewest) == newest,
            "wrapped history finds retained newest frame");
    Require(history.FindFrame(expectedOldest - 1u) == nullptr,
            "wrapped history cannot return evicted frame");
    Require(history.OldestFirst(TelemetryHistoryCapacity) == nullptr,
            "ring access rejects index at capacity boundary");
    Require(history.NewestFirst(TelemetryHistoryCapacity) == nullptr,
            "reverse ring access rejects index at capacity boundary");
}

static void WrappedWholeWindow()
{
    auto history = BuildLongHistory(700);
    const auto window = history.WholeWindow();
    Require(window.Valid,
            "wrapped history whole window valid");
    Require(window.FrameCount == TelemetryHistoryCapacity,
            "wrapped whole window covers retained ring only");
    Require(window.EndFrame == window.BeginFrame +
            TelemetryHistoryCapacity - 1u,
            "wrapped window retains contiguous engine frame numbers");
    Require(window.EndClockSeconds > window.BeginClockSeconds,
            "wrapped window retains increasing physics clock");
    Require(window.DurationSeconds > 50.0,
            "wrapped window retains substantial measured duration");

    const auto firstQuarter = history.WindowByIndices(0, 127);
    const auto secondQuarter = history.WindowByIndices(128, 255);
    const auto thirdQuarter = history.WindowByIndices(256, 383);
    const auto fourthQuarter = history.WindowByIndices(384, 511);
    Require(firstQuarter.Valid && secondQuarter.Valid &&
            thirdQuarter.Valid && fourthQuarter.Valid,
            "all four retained ring quarters form valid windows");
    Require(firstQuarter.FrameCount == 128 &&
            secondQuarter.FrameCount == 128 &&
            thirdQuarter.FrameCount == 128 &&
            fourthQuarter.FrameCount == 128,
            "ring quarters contain equal frame counts");
    Require(firstQuarter.EndFrame + 1u == secondQuarter.BeginFrame &&
            secondQuarter.EndFrame + 1u == thirdQuarter.BeginFrame &&
            thirdQuarter.EndFrame + 1u == fourthQuarter.BeginFrame,
            "ring quarter windows remain frame-contiguous");
}

static void WrappedExactClockSeeking()
{
    auto history = BuildLongHistory(700);
    for (std::size_t index = 0;
         index < history.Size();
         index += 17)
    {
        const auto* source = history.OldestFirst(index);
        Require(source,
                "retained long-run source frame exists");
        const auto sample = history.SampleAtClock(
            source->Source.PhysicsClockSeconds);
        Require(sample.has_value() && sample->Valid,
                "exact retained clock can be sampled after ring wrap");
        const auto frameNumber =
            source->Source.Cars.front().Identity.Frame;
        Require(sample->EarlierFrame == frameNumber &&
                sample->LaterFrame == frameNumber,
                "exact retained clock returns direct frame after ring wrap");
        Require(!sample->Interpolated,
                "exact long-run clock is never mislabeled interpolation");
        Require(std::abs(sample->Source.PhysicsClockSeconds -
                source->Source.PhysicsClockSeconds) < 1.0e-9,
                "exact long-run sample preserves source clock");
    }

    const auto* oldest = history.OldestFirst(0);
    const auto* newest = history.NewestFirst(0);
    Require(oldest && newest,
            "wrapped seek boundaries exist");
    Require(!history.SampleAtClock(
                oldest->Source.PhysicsClockSeconds - 0.001).has_value(),
            "seek before retained history rejected");
    Require(!history.SampleAtClock(
                newest->Source.PhysicsClockSeconds + 0.001).has_value(),
            "seek after retained history rejected");
}

static void WrappedInterpolationSeeking()
{
    auto history = BuildLongHistory(620);
    for (std::size_t index = 0;
         index + 1 < history.Size();
         index += 23)
    {
        const auto* earlier = history.OldestFirst(index);
        const auto* later = history.OldestFirst(index + 1);
        Require(earlier && later,
                "wrapped interpolation frame pair exists");
        const double quarterClock =
            earlier->Source.PhysicsClockSeconds +
            0.25 * (later->Source.PhysicsClockSeconds -
                    earlier->Source.PhysicsClockSeconds);
        const auto sample = history.SampleAtClock(quarterClock);
        Require(sample.has_value() && sample->Valid,
                "wrapped quarter-frame interpolation valid");
        Require(sample->Interpolated,
                "quarter-frame sample reports interpolation");
        Require(std::abs(sample->Alpha - 0.25) < 1.0e-8,
                "quarter-frame sample preserves interpolation alpha");
        Require(sample->EarlierFrame ==
                earlier->Source.Cars.front().Identity.Frame,
                "wrapped interpolation records earlier frame");
        Require(sample->LaterFrame ==
                later->Source.Cars.front().Identity.Frame,
                "wrapped interpolation records later frame");
        for (int slot = 0; slot < FleetSize; ++slot)
        {
            const auto& interpolated =
                sample->Source.Cars[static_cast<std::size_t>(slot)];
            const auto& a =
                earlier->Source.Cars[static_cast<std::size_t>(slot)];
            const auto& b =
                later->Source.Cars[static_cast<std::size_t>(slot)];
            Require(interpolated.PositionCm.X >=
                    std::min(a.PositionCm.X, b.PositionCm.X) - Epsilon &&
                    interpolated.PositionCm.X <=
                    std::max(a.PositionCm.X, b.PositionCm.X) + Epsilon,
                    "interpolated position stays between source endpoints");
            Require(interpolated.Identity.Actor == a.Identity.Actor &&
                    interpolated.Identity.Actor == b.Identity.Actor,
                    "interpolation never changes actor identity");
        }
    }
}

static void LongRunCarStatistics()
{
    auto history = BuildLongHistory(700);
    const auto window = history.WholeWindow();
    for (int slot = 0; slot < FleetSize; ++slot)
    {
        const auto stats = history.AnalyzeCar(slot, window);
        Require(stats.Valid,
                "long-run per-car stats valid");
        Require(stats.Frames == TelemetryHistoryCapacity,
                "long-run per-car stats use retained ring");
        Require(stats.Actor == 90000u +
                static_cast<std::uint64_t>(slot),
                "long-run per-car stats retain actor identity");
        Require(stats.DurationSeconds > 50.0,
                "long-run car stats retain measured duration");
        Require(stats.MeasuredTravelCm > 100000.0,
                "long-run car stats retain substantial physical travel");
        Require(stats.TrackProgressCm > 100000.0,
                "long-run car stats retain substantial track progress");
        Require(stats.MeanSpeedCmS > 2500.0 &&
                stats.MeanSpeedCmS < 4000.0,
                "long-run mean speed remains in fixture range");
        Require(stats.MinimumSpeedCmS <= stats.MeanSpeedCmS + 1.0e-6 &&
                stats.MeanSpeedCmS <= stats.MaximumSpeedCmS + 1.0e-6,
                "long-run mean speed bounded by extrema within numeric tolerance");
        Require(stats.SpeedStandardDeviationCmS < 1.0,
                "constant physical speed has near-zero deviation");
        Require(stats.MaximumAccelerationCmS2 < 1.0,
                "constant physical speed has near-zero acceleration");
        Require(stats.MinimumConfidence > 0.99,
                "long-run confidence remains high");
        Require(stats.OriginalPhysicsOnly,
                "long-run car stats use only original physics");
    }
}

static void LongRunPairStatistics()
{
    auto history = BuildLongHistory(700);
    const auto window = history.WholeWindow();
    int validPairs = 0;
    for (int first = 0; first < FleetSize; ++first)
    {
        for (int second = first + 1; second < FleetSize; ++second)
        {
            const auto stats = history.AnalyzePair(
                first,
                second,
                window);
            Require(stats.Valid,
                    "long-run pair stats valid");
            Require(stats.Frames == TelemetryHistoryCapacity,
                    "long-run pair stats cover retained ring");
            Require(stats.FirstSlot == first &&
                    stats.SecondSlot == second,
                    "long-run pair stats preserve canonical slots");
            Require(stats.FirstActor != 0 &&
                    stats.SecondActor != 0 &&
                    stats.FirstActor != stats.SecondActor,
                    "long-run pair stats preserve distinct actors");
            Require(stats.StableIdentity,
                    "long-run pair identity remains stable");
            Require(stats.MinimumCenterDistanceCm >= 0.0,
                    "long-run pair center distance nonnegative");
            Require(stats.MeanAbsoluteForwardSeparationCm >= 0.0,
                    "long-run pair mean forward separation nonnegative");
            Require(stats.MeanAbsoluteLateralSeparationCm >= 0.0,
                    "long-run pair mean lateral separation nonnegative");
            Require(stats.MeanClosingSpeedCmS >= 0.0,
                    "long-run pair closing speed nonnegative");
            ++validPairs;
        }
    }
    Require(validPairs == PairCount,
            "all fifteen long-run physical pairs analyzed");
}

static void LongRunFleetStatistics()
{
    auto history = BuildLongHistory(700);
    const auto stats = history.AnalyzeFleet(history.WholeWindow());
    Require(stats.Valid,
            "long-run fleet stats valid");
    Require(stats.Frames == TelemetryHistoryCapacity,
            "long-run fleet stats cover retained ring");
    Require(stats.DurationSeconds > 50.0,
            "long-run fleet stats retain duration");
    Require(stats.MeanFleetSpeedCmS > 2500.0,
            "long-run fleet mean speed positive");
    Require(stats.MaximumFleetSpeedCmS >=
            stats.MeanFleetSpeedCmS,
            "fleet maximum speed bounds mean");
    Require(stats.MeanFleetSpreadCm > 0.0,
            "fleet spread remains measurable");
    Require(stats.MaximumFleetSpreadCm >=
            stats.MeanFleetSpreadCm,
            "fleet maximum spread bounds mean");
    Require(stats.MinimumConfidence > 0.99,
            "fleet minimum confidence remains high");
    Require(stats.NearestCenterDistanceCm > 0.0,
            "fleet nearest physical car distance positive");
    Require(stats.OfficialRaceStateUntouched,
            "fleet analytics never alter official race state");
    Require(stats.EngineControlUntouched,
            "fleet analytics never alter engine controls");
    for (const auto& car : stats.Cars)
    {
        Require(car.Valid && car.OriginalPhysicsOnly,
                "fleet aggregate embeds valid original-physics car stats");
    }
    for (const auto& pair : stats.Pairs)
    {
        Require(pair.Valid && pair.StableIdentity,
                "fleet aggregate embeds valid stable pair stats");
    }
}

static void LongRunEvidenceDeterminism()
{
    auto firstHistory = BuildLongHistory(700);
    auto secondHistory = BuildLongHistory(700);
    const auto firstManifest = BuildEvidenceManifest(
        firstHistory,
        firstHistory.WholeWindow());
    const auto secondManifest = BuildEvidenceManifest(
        secondHistory,
        secondHistory.WholeWindow());
    Require(firstManifest.Valid && secondManifest.Valid,
            "long-run evidence manifests valid");
    Require(firstManifest.FrameCount == TelemetryHistoryCapacity &&
            secondManifest.FrameCount == TelemetryHistoryCapacity,
            "long-run evidence manifests cover bounded retained frames");
    Require(EvidenceManifestsEqual(firstManifest, secondManifest),
            "identical long runs yield identical evidence manifests");
    Require(firstManifest.ChainDigest == secondManifest.ChainDigest,
            "identical long runs yield identical chain digest");
    Require(firstManifest.ContentDigest == secondManifest.ContentDigest,
            "identical long runs yield identical content digest");
    Require(firstManifest.ContinuousFrames &&
            firstManifest.StableRoster &&
            firstManifest.ObserverReadOnly,
            "long-run evidence certifies continuity roster and read-only source");

    const auto firstHalf = firstHistory.WindowByIndices(0, 255);
    const auto secondHalf = firstHistory.WindowByIndices(256, 511);
    const auto firstChunk = DigestEvidenceChunk(firstHistory, firstHalf);
    const auto secondChunk = DigestEvidenceChunk(firstHistory, secondHalf);
    Require(firstChunk.Valid && secondChunk.Valid,
            "long-run half-ring evidence chunks valid");
    Require(firstChunk.FrameCount == 256 &&
            secondChunk.FrameCount == 256,
            "long-run half-ring chunks have expected counts");
    Require(firstChunk.Digest != secondChunk.Digest,
            "different long-run frame ranges have distinct chunk digests");
}

static void LongRunPackOrderPaceQuality()
{
    auto history = BuildLongHistory(700);
    const auto window = history.WholeWindow();
    const auto packs = AnalyzePackWindow(history, window);
    const auto order = AnalyzeObservedOrderWindow(history, window);
    const auto pace = AnalyzeFleetPaceTrend(history, window);
    const auto quality = AnalyzeSessionTelemetryQuality(history, window);
    const auto health = AnalyzeSessionHealth(history, window);
    const auto consistency = AnalyzeFleetConsistency(history, window);

    Require(packs.Valid && packs.Frames == TelemetryHistoryCapacity,
            "long-run pack analysis valid");
    Require(order.Valid && order.Frames == TelemetryHistoryCapacity,
            "long-run observed-order analysis valid");
    Require(pace.Valid,
            "long-run pace trend valid");
    Require(quality.Valid && quality.Frames == TelemetryHistoryCapacity,
            "long-run telemetry quality valid");
    Require(health.Valid && health.Frames == TelemetryHistoryCapacity,
            "long-run session health valid");
    Require(consistency.Valid,
            "long-run consistency analysis valid");

    Require(order.OfficialClassificationUntouched,
            "long-run observed order never becomes official result");
    Require(order.VehicleControlsUntouched,
            "long-run observed order never controls cars");
    Require(pace.OfficialClassificationUntouched,
            "long-run pace never becomes official result");
    Require(pace.VehicleControlsUntouched,
            "long-run pace never controls cars");
    Require(quality.ObserverReadOnly,
            "long-run quality observer remains read-only");
    Require(health.ObserverReadOnly,
            "long-run health observer remains read-only");
    Require(consistency.ObserverReadOnly,
            "long-run consistency observer remains read-only");

    Require(quality.StableRoster && quality.ContinuousFrames,
            "long-run quality certifies retained source continuity");
    Require(quality.OriginalPhysicsOnly,
            "long-run quality certifies original physical source");
    Require(quality.MeanScore >= quality.MinimumScore,
            "long-run quality mean bounds minimum score");
    Require(pace.FastestMeanSpeedSlot >= 0,
            "long-run pace identifies fastest measured slot");
    Require(pace.StrongerCars + pace.WeakerCars + pace.StableCars == FleetSize,
            "long-run pace classifies every physical car");
}

static void IncidentRingCapacityWrap()
{
    PhysicalRaceIncidentAnalyzer incidents;
    Require(incidents.Configure({}),
            "incident stress analyzer configures");
    auto frame = MakeNearMissFrame();
    frame.Cars[0].VelocityCmS = {3000.0, 0.0};
    frame.Cars[1].VelocityCmS = {3000.0, 0.0};
    Require(incidents.Observe(frame) == IncidentFault::None,
            "incident stress baseline accepted");

    // Alternate between near-miss clearance and wider lateral separation.
    // Each 150 cm per-car lateral move remains inside the physical travel
    // allowance while repeatedly opening and closing a genuine episode.
    bool separated = false;
    for (int tick = 1; tick < 420; ++tick)
    {
        Advance(frame);
        if (tick % 2 == 0)
        {
            if (!separated)
            {
                frame.Cars[0].PositionCm.Y -= 150.0;
                frame.Cars[0].TrackLateralOffsetCm -= 150.0;
                frame.Cars[1].PositionCm.Y += 150.0;
                frame.Cars[1].TrackLateralOffsetCm += 150.0;
                separated = true;
            }
        }
        else if (separated)
        {
            frame.Cars[0].PositionCm.Y += 150.0;
            frame.Cars[0].TrackLateralOffsetCm += 150.0;
            frame.Cars[1].PositionCm.Y -= 150.0;
            frame.Cars[1].TrackLateralOffsetCm -= 150.0;
            separated = false;
        }
        Require(incidents.Observe(frame) == IncidentFault::None,
                "incident stress frame accepted");
    }
    const auto summary = incidents.Snapshot();
    Require(summary.AcceptedFrames == 420,
            "incident stress observer counts every physical frame");
    Require(summary.NearMissesBegan > 150,
            "incident stress run creates many independent near-miss episodes");
    Require(summary.NearMissesEnded > 150,
            "incident stress run closes many near-miss episodes");
    Require(incidents.Size() == IncidentCapacity,
            "incident event ring remains bounded at capacity");
    Require(incidents.OldestFirst(IncidentCapacity) == nullptr,
            "incident ring rejects out-of-range access");
    Require(incidents.NewestFirst(IncidentCapacity) == nullptr,
            "incident reverse ring rejects out-of-range access");
    for (std::size_t index = 0; index < incidents.Size(); ++index)
    {
        const auto* event = incidents.OldestFirst(index);
        Require(event && event->Valid,
                "retained incident stress event valid");
        Require(!event->ObserverIssuedPenalty &&
                !event->ObserverChangedClassification &&
                !event->ObserverChangedVehicleControl,
                "retained incident stress event remains diagnostic only");
    }
}

static void ReplayBookmarkCapacityWrap()
{
    auto history = BuildLongHistory(260);
    PhysicalRaceReplayTimeline replay;
    Require(replay.Bind(history),
            "replay stress timeline binds source history");
    const std::size_t requested = 230;
    for (std::size_t index = 0; index < requested; ++index)
    {
        const auto* source = history.OldestFirst(index);
        Require(source,
                "replay stress source frame exists");
        Require(replay.AddManualObservation(
                    history,
                    source->Source.Cars.front().Identity.Frame,
                    static_cast<int>(index % FleetSize),
                    static_cast<int>((index + 1) % FleetSize)),
                "replay stress bookmark accepted");
    }
    Require(replay.Size() == ReplayBookmarkCapacity,
            "replay bookmark ring remains bounded at capacity");
    Require(replay.OldestFirst(ReplayBookmarkCapacity) == nullptr,
            "replay ring rejects out-of-range access");
    const auto* oldest = replay.OldestFirst(0);
    const auto* newest = replay.OldestFirst(replay.Size() - 1);
    Require(oldest && newest && oldest->Valid && newest->Valid,
            "wrapped replay retains valid boundary bookmarks");
    Require(oldest->ClockSeconds < newest->ClockSeconds,
            "wrapped replay remains chronologically sorted");
    for (std::size_t index = 0; index < replay.Size(); ++index)
    {
        const auto* bookmark = replay.OldestFirst(index);
        Require(bookmark && bookmark->Valid,
                "retained replay stress bookmark valid");
        Require(bookmark->SourceDigest != 0,
                "retained replay bookmark keeps source digest");
        Require(bookmark->OfficialRaceStateUntouched &&
                bookmark->VehicleControlUntouched,
                "retained replay bookmark remains read-only");
    }
}

static void ReviewerBeyondHistoryCapacity()
{
    PhysicalRaceSessionReviewer reviewer;
    Require(reviewer.Configure({}),
            "long-run integrated reviewer configures");
    auto frame = MakeFrame();
    constexpr int TotalFrames = 620;
    for (int tick = 0; tick < TotalFrames; ++tick)
    {
        if (tick > 0)
        {
            SetSmoothControls(frame, tick * 0.05);
            Advance(frame);
        }
        Require(reviewer.Observe(frame),
                "long-run integrated reviewer accepts source frame");
    }
    Require(reviewer.Accepted() == TotalFrames,
            "integrated reviewer counts all long-run source frames");
    Require(reviewer.Rejected() == 0,
            "clean long-run integrated review has no rejects");
    Require(reviewer.GetHistory().Size() == TelemetryHistoryCapacity,
            "integrated reviewer history remains bounded");
    const auto review = reviewer.BuildReview();
    Require(review.Valid,
            "integrated reviewer produces review after history wrap");
    RequireReviewReadOnly(review);
    Require(review.AcceptedFrames == TotalFrames,
            "integrated review preserves lifetime accepted count");
    Require(review.Window.FrameCount == TelemetryHistoryCapacity,
            "integrated review analyzes retained bounded window");
    Require(review.Evidence.FrameCount == TelemetryHistoryCapacity,
            "integrated review evidence analyzes retained bounded window");
    Require(review.Fleet.Frames == TelemetryHistoryCapacity,
            "integrated review fleet stats analyze retained bounded window");
    Require(review.Quality.Frames == TelemetryHistoryCapacity,
            "integrated review quality analyzes retained bounded window");
    Require(review.Order.Frames == TelemetryHistoryCapacity,
            "integrated review order analyzes retained bounded window");
    Require(review.EvidenceChainStable,
            "integrated wrapped review retains stable evidence chain");
}

static void RejectedCopiesDoNotBreakLongRun()
{
    PhysicalRaceTelemetryHistory history;
    Require(history.Configure({}),
            "rejected-copy long history configures");
    auto frame = MakeFrame();
    Require(history.Append(frame) == HistoryFault::None,
            "rejected-copy baseline accepted");
    int invalidCopies = 0;
    for (int tick = 1; tick < 300; ++tick)
    {
        if (tick % 37 == 0)
        {
            auto invalid = frame;
            Advance(invalid);
            invalid.EngineCommandIssuedByObserver = true;
            Require(history.Append(invalid) == HistoryFault::InvalidFrame,
                    "periodic observer-controlled copy rejected");
            ++invalidCopies;
        }
        Advance(frame);
        Require(history.Append(frame) == HistoryFault::None,
                "genuine long-run continuation accepted after invalid copy");
    }
    Require(history.Accepted() == 300,
            "all genuine source frames accepted");
    Require(history.Rejected() ==
            static_cast<std::uint64_t>(invalidCopies),
            "all invalid copies counted exactly once");
    Require(history.Size() == 300,
            "sub-capacity genuine frames retained despite invalid copies");
    const auto manifest = BuildEvidenceManifest(
        history,
        history.WholeWindow());
    Require(manifest.Valid && manifest.FrameCount == 300,
            "invalid copies never contaminate evidence chain");
    Require(manifest.ContinuousFrames && manifest.StableRoster,
            "genuine source remains continuous after rejected copies");
}

static void SessionEpochReplacementClearsHistory()
{
    PhysicalRaceTelemetryHistory history;
    Require(history.Configure({}),
            "epoch replacement history configures");
    auto frame = MakeFrame();
    for (int tick = 0; tick < 30; ++tick)
    {
        if (tick > 0)
        {
            Advance(frame);
        }
        Require(history.Append(frame) == HistoryFault::None,
                "pre-epoch source accepted");
    }
    Require(history.Size() == 30,
            "pre-epoch history accumulated");
    Advance(frame);
    ChangeSession(frame, 1);
    Require(history.Append(frame) == HistoryFault::None,
            "new session epoch accepted as fresh source");
    Require(history.EpochResetCount() == 1,
            "new session increments epoch reset count");
    Require(history.Size() == 1,
            "new session clears stale prior history");
    const auto* only = history.OldestFirst(0);
    Require(only && only->Source.Cars.front().Identity.Session == 7002,
            "retained post-reset frame belongs to new session");

    for (int tick = 0; tick < 20; ++tick)
    {
        Advance(frame);
        Require(history.Append(frame) == HistoryFault::None,
                "post-epoch source remains continuous");
    }
    Require(history.Size() == 21,
            "post-epoch history rebuilds independently");
    const auto manifest = BuildEvidenceManifest(
        history,
        history.WholeWindow());
    Require(manifest.Valid && manifest.Session == 7002,
            "post-epoch evidence binds only new session");
}

static void LongRunWindowByClock()
{
    auto history = BuildLongHistory(700);
    const auto* start = history.OldestFirst(100);
    const auto* finish = history.OldestFirst(300);
    Require(start && finish,
            "clock-window boundaries exist");
    const auto window = history.WindowByClock(
        start->Source.PhysicsClockSeconds,
        finish->Source.PhysicsClockSeconds);
    Require(window.Valid,
            "clock-selected long-run window valid");
    Require(window.BeginOldestIndex == 100 &&
            window.EndOldestIndex == 300,
            "clock-selected window resolves expected ring indices");
    Require(window.FrameCount == 201,
            "clock-selected window includes both endpoints");
    Require(window.BeginFrame ==
            start->Source.Cars.front().Identity.Frame &&
            window.EndFrame ==
            finish->Source.Cars.front().Identity.Frame,
            "clock-selected window preserves engine frame endpoints");
    Require(!history.WindowByClock(
                finish->Source.PhysicsClockSeconds,
                start->Source.PhysicsClockSeconds).Valid,
            "reversed clock range rejected");
    Require(!history.WindowByClock(-1.0, 1.0).Valid,
            "out-of-retained-range clock window rejected");
}

static void LongRunReadOnlyCoachSweep()
{
    auto history = BuildLongHistory(700);
    for (std::size_t index = 0;
         index < history.Size();
         index += 31)
    {
        const auto* frame = history.OldestFirst(index);
        Require(frame,
                "coach sweep source frame exists");
        for (int slot = 0; slot < FleetSize; ++slot)
        {
            const auto coach = BuildDriverCoachSnapshot(*frame, slot);
            Require(coach.Valid,
                    "coach sweep snapshot valid even when no cue required");
            Require(coach.SubjectSlot == slot,
                    "coach sweep preserves subject slot");
            Require(coach.SubjectActor ==
                    frame->Source.Cars[static_cast<std::size_t>(slot)].Identity.Actor,
                    "coach sweep preserves subject actor");
            Require(coach.ReadOnlyAdvice,
                    "coach sweep remains read-only");
            Require(coach.NearestTrafficSlot >= 0 &&
                    coach.NearestTrafficSlot < FleetSize &&
                    coach.NearestTrafficSlot != slot,
                    "coach sweep resolves a different nearest traffic slot");
            Require(Finite(coach.NearestTrafficDistanceCm) &&
                    coach.NearestTrafficDistanceCm > 0.0,
                    "coach sweep nearest traffic distance finite and positive");
            for (int cueIndex = 0;
                 cueIndex < coach.CueCount;
                 ++cueIndex)
            {
                const auto& cue =
                    coach.Cues[static_cast<std::size_t>(cueIndex)];
                Require(cue.Valid,
                        "coach sweep cue valid");
                Require(!cue.SuggestedThrottleChange &&
                        !cue.SuggestedBrakeChange &&
                        !cue.SuggestedSteeringChange &&
                        !cue.OfficialPenaltySuggested,
                        "coach sweep cue never becomes control or penalty command");
            }
        }
    }
}

int main()
{
    HistoryCapacityWrap();
    WrappedWholeWindow();
    WrappedExactClockSeeking();
    WrappedInterpolationSeeking();
    LongRunCarStatistics();
    LongRunPairStatistics();
    LongRunFleetStatistics();
    LongRunEvidenceDeterminism();
    LongRunPackOrderPaceQuality();
    IncidentRingCapacityWrap();
    ReplayBookmarkCapacityWrap();
    ReviewerBeyondHistoryCapacity();
    RejectedCopiesDoNotBreakLongRun();
    SessionEpochReplacementClearsHistory();
    LongRunWindowByClock();
    LongRunReadOnlyCoachSweep();
    std::cout << "PhysicalRaceTelemetryLongRun OK\n";
}
