#include "PhysicalRaceTelemetryTestFixtures.h"

#include <cstddef>
#include <cstdint>
#include <iostream>

using namespace latebrake::racecraft::telemetry;
using namespace latebrake::racecraft::telemetry::test;

static void ReviewSettingsValidation()
{
    SessionReviewSettings settings;
    Require(ValidSessionReviewSettings(settings),
            "default session review settings valid");

    auto invalid = settings;
    invalid.MinimumReviewFrames = 2;
    Require(!ValidSessionReviewSettings(invalid),
            "review minimum respects pace, quality and consistency windows");

    invalid = settings;
    invalid.Pace.MinimumFrames = TelemetryHistoryCapacity + 1;
    Require(!ValidSessionReviewSettings(invalid),
            "review rejects impossible pace window");

    invalid = settings;
    invalid.Quality.MinimumFrames = 1;
    Require(!ValidSessionReviewSettings(invalid),
            "review rejects undersized quality window");

    invalid = settings;
    invalid.Order.CloseBattleGapCm = invalid.Order.BattleGapCm + 10.0;
    Require(!ValidSessionReviewSettings(invalid),
            "review validates observed-order settings");

    invalid = settings;
    invalid.Coach.MinimumConfidence = 1.1;
    Require(!ValidSessionReviewSettings(invalid),
            "review validates coach settings");
}

static void IncompleteReviewRemainsInvalid()
{
    PhysicalRaceSessionReviewer reviewer;
    Require(reviewer.Configure({}),
            "session reviewer configures");
    auto frame = MakeFrame();
    for (int tick = 0; tick < 8; ++tick)
    {
        if (tick > 0)
        {
            Advance(frame);
        }
        Require(reviewer.Observe(frame),
                "short session source frame accepted");
    }
    const auto review = reviewer.BuildReview();
    Require(!review.Valid,
            "short session cannot impersonate complete review");
    Require(review.Window.FrameCount == 0,
            "invalid short review does not publish partial summary");
    Require(reviewer.Accepted() == 8,
            "short review still counts qualified source observations");
    Require(reviewer.Rejected() == 0,
            "qualified short source does not count as rejected");
}

static void StableEndToEndReview()
{
    PhysicalRaceSessionReviewer reviewer;
    Require(reviewer.Configure({}),
            "stable end-to-end reviewer configures");
    auto frame = MakeFrame();
    for (int tick = 0; tick < 40; ++tick)
    {
        if (tick > 0)
        {
            SetSmoothControls(frame, tick * 0.11);
            Advance(frame);
        }
        Require(reviewer.Observe(frame),
                "stable session frame accepted by integrated reviewer");
    }
    const auto review = reviewer.BuildReview();
    Require(review.Valid,
            "stable physical session produces integrated review");
    RequireReviewReadOnly(review);
    Require(review.AcceptedFrames == 40 && review.RejectedFrames == 0,
            "integrated review tracks accepted and rejected frames");
    Require(review.Window.Valid && review.Window.FrameCount == 40,
            "integrated review uses full physical history");
    Require(review.Fleet.Valid && review.Fleet.Frames == 40,
            "fleet summary covers complete session");
    Require(review.Packs.Valid && review.Packs.Frames == 40,
            "pack summary covers complete session");
    Require(review.Health.Valid,
            "session health integrated into review");
    Require(review.Consistency.Valid,
            "consistency integrated into review");
    Require(review.Order.Valid && review.Order.Frames == 40,
            "observed physical order integrated into review");
    Require(review.Pace.Valid,
            "pace trend integrated into review");
    Require(review.Quality.Valid && review.Quality.Frames == 40,
            "source quality integrated into review");
    Require(review.Evidence.Valid && review.Evidence.FrameCount == 40,
            "evidence manifest integrated into review");
    Require(review.EvidenceChainStable,
            "session review certifies deterministic continuous evidence chain");
    Require(review.Evidence.ObserverReadOnly,
            "evidence manifest remains read-only");
    Require(review.Quality.ObserverReadOnly,
            "quality report remains read-only");
    Require(review.Order.OfficialClassificationUntouched,
            "observed order remains non-authoritative");
    Require(review.Pace.OfficialClassificationUntouched,
            "pace review remains non-authoritative");
    for (const auto& coach : review.Coach)
    {
        Require(coach.Valid && coach.ReadOnlyAdvice,
                "each physical car receives valid read-only coach snapshot");
    }
}

static void ReviewRejectsInvalidSourceWithoutPoisoningHistory()
{
    PhysicalRaceSessionReviewer reviewer;
    Require(reviewer.Configure({}),
            "invalid-source reviewer configures");
    auto frame = MakeFrame();
    Require(reviewer.Observe(frame),
            "invalid-source baseline accepted");

    auto invalid = frame;
    Advance(invalid);
    invalid.EngineCommandIssuedByObserver = true;
    Require(!reviewer.Observe(invalid),
            "observer-issued engine command rejects source frame");
    Require(reviewer.Rejected() == 1,
            "rejected source counted exactly once");
    Require(reviewer.GetHistory().Size() == 1,
            "rejected source does not enter history");

    Advance(frame);
    Require(reviewer.Observe(frame),
            "next genuinely continuous source frame remains acceptable");
    Require(reviewer.GetHistory().Size() == 2,
            "history resumes after invalid copy without missing-frame poison");
}

static void ReviewRejectsRosterReplacement()
{
    PhysicalRaceSessionReviewer reviewer;
    Require(reviewer.Configure({}),
            "roster reviewer configures");
    auto frame = MakeFrame();
    Require(reviewer.Observe(frame),
            "roster baseline accepted");
    Advance(frame);
    ChangeRoster(frame, 3);
    Require(!reviewer.Observe(frame),
            "unannounced actor replacement rejected by history");
    Require(reviewer.Rejected() == 1,
            "roster replacement counted rejected");
    Require(reviewer.GetHistory().RosterResetCount() == 1,
            "history records roster reset");
    Require(!reviewer.BuildReview().Valid,
            "roster-replaced short source cannot publish review");
}

static void IntegratedIncidentReview()
{
    PhysicalRaceSessionReviewer reviewer;
    Require(reviewer.Configure({}),
            "incident session reviewer configures");
    auto frame = MakeNearMissFrame();
    Require(reviewer.Observe(frame),
            "incident session first near-miss frame accepted");
    for (int tick = 1; tick < 24; ++tick)
    {
        Advance(frame);
        if (tick == 5)
        {
            frame.Cars[0].PositionCm.Y -= 140.0;
            frame.Cars[0].TrackLateralOffsetCm -= 140.0;
            frame.Cars[1].PositionCm.Y += 140.0;
            frame.Cars[1].TrackLateralOffsetCm += 140.0;
        }
        Require(reviewer.Observe(frame),
                "incident session continuous frame accepted");
    }
    const auto review = reviewer.BuildReview();
    Require(review.Valid,
            "incident-bearing physical session still produces review");
    Require(review.Incidents.NearMissesBegan >= 1,
            "review includes measured near-miss begin");
    Require(review.Incidents.NearMissesEnded >= 1,
            "review includes measured near-miss end");
    Require(review.ReplayBookmarks >= 1,
            "incident review generates replay bookmark");
    Require(review.Fleet.FramesWithNearMiss >= 1,
            "fleet statistics retain near-miss source frames");
    RequireReviewReadOnly(review);
}

static Frame MakeIntegratedPassFrame()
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

static void IntegratedPassReview()
{
    PhysicalRaceSessionReviewer reviewer;
    Require(reviewer.Configure({}),
            "pass session reviewer configures");
    auto frame = MakeIntegratedPassFrame();
    Require(reviewer.Observe(frame),
            "pass session baseline accepted");
    for (int tick = 1; tick < 30; ++tick)
    {
        Advance(frame);
        Require(reviewer.Observe(frame),
                "pass session source frame accepted");
    }
    const auto review = reviewer.BuildReview();
    Require(review.Valid,
            "pass-bearing session produces review");
    Require(review.Passes.Attempts >= 1,
            "review includes physical pass attempt");
    Require(review.Passes.CompletedPasses >= 1,
            "review includes completed physical pass");
    Require(review.Passes.PassesByCar[0] >= 1,
            "review attributes observed pass to faster car");
    Require(review.Order.Transitions >= 1,
            "observed order sees physical pass transition");
    Require(review.ReplayBookmarks >= 1,
            "pass event imported to replay timeline");
    RequireReviewReadOnly(review);
}

static void ReplayFromIntegratedReview()
{
    PhysicalRaceSessionReviewer reviewer;
    Require(reviewer.Configure({}),
            "replay session reviewer configures");
    auto frame = MakeNearMissFrame();
    for (int tick = 0; tick < 20; ++tick)
    {
        if (tick > 0)
        {
            Advance(frame);
        }
        Require(reviewer.Observe(frame),
                "replay session source accepted");
    }
    const auto review = reviewer.BuildReview();
    Require(review.Valid && reviewer.GetReplay().Size() >= 1,
            "integrated review builds replay timeline");
    const auto* source = reviewer.GetHistory().OldestFirst(10);
    Require(source,
            "integrated replay source exists");
    const auto seek = reviewer.GetReplay().Seek(
        reviewer.GetHistory(),
        source->Source.PhysicsClockSeconds);
    Require(seek.Valid && seek.Sample.Valid,
            "integrated replay seeks exact physical source time");
    Require(seek.Sample.EarlierFrame ==
            source->Source.Cars.front().Identity.Frame,
            "integrated replay retains exact engine frame identity");
}

static void ResetClearsAllIntegratedState()
{
    PhysicalRaceSessionReviewer reviewer;
    Require(reviewer.Configure({}),
            "reset reviewer configures");
    auto frame = MakeFrame();
    for (int tick = 0; tick < 15; ++tick)
    {
        if (tick > 0)
        {
            Advance(frame);
        }
        Require(reviewer.Observe(frame),
                "reset scenario source accepted");
    }
    Require(reviewer.BuildReview().Valid,
            "reset scenario creates review first");
    reviewer.Reset();
    Require(reviewer.Accepted() == 0 && reviewer.Rejected() == 0,
            "reset clears integrated counters");
    Require(reviewer.GetHistory().Empty(),
            "reset clears telemetry history");
    Require(reviewer.GetIncidents().Size() == 0,
            "reset clears incident timeline");
    Require(reviewer.GetPasses().Size() == 0,
            "reset clears pass timeline");
    Require(reviewer.GetReplay().Size() == 0,
            "reset clears replay bookmarks");
    Require(!reviewer.Review().Valid,
            "reset clears cached review");
}

int main()
{
    ReviewSettingsValidation();
    IncompleteReviewRemainsInvalid();
    StableEndToEndReview();
    ReviewRejectsInvalidSourceWithoutPoisoningHistory();
    ReviewRejectsRosterReplacement();
    IntegratedIncidentReview();
    IntegratedPassReview();
    ReplayFromIntegratedReview();
    ResetClearsAllIntegratedState();
    std::cout << "PhysicalRaceSessionReview OK\n";
}
