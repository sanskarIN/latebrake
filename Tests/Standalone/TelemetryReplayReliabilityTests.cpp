#include "Racing/RaceProgress.h"
#include "Telemetry/TelemetryReplayBuffer.h"

#include <cmath>
#include <iostream>
#include <limits>
#include <string>

namespace
{
void Require(bool condition, const std::string& message)
{
    if (!condition)
    {
        std::cerr << "FAIL: " << message << "\n";
        std::exit(1);
    }
}

using namespace latebrake::engineering;

TelemetryFrame MakeFrame(std::uint64_t session, std::uint64_t actor,
                         std::uint64_t ordinal, double t, double x)
{
    TelemetryFrame f{};
    f.Identity.SessionToken = session;
    f.Identity.ActorToken = actor;
    f.Identity.FrameOrdinal = ordinal;
    f.Identity.Trust = TelemetryTrust::EngineObserved;
    f.MonotonicSeconds = t;
    f.RaceClockSeconds = t;
    f.Race.CurrentLapSeconds = t;
    f.Race.LapIndex = 0;
    f.Race.SectorIndex = 0;
    f.Race.EnginePhysicsReady = true;
    f.Dynamics.WorldPositionCm = {x, 0.0, 0.0};
    f.Dynamics.WorldVelocityCmS = {2000.0, 0.0, 0.0};
    f.Dynamics.YawRadians = 0.0;
    f.Dynamics.EngineTemperatureCelsius = 90.0;
    f.Dynamics.BrakeTemperatureCelsius = 250.0;
    f.Dynamics.FuelFraction = 0.85;
    f.Controls.Throttle = 0.7;
    f.Controls.Brake = 0.0;
    f.Controls.Steering = 0.0;
    f.Environment.Surface = TelemetrySurface::Asphalt;
    f.Environment.OnPhysicalPavement = true;
    return f;
}

TelemetryKinematics MakeMotion(double speed = 2000.0)
{
    TelemetryKinematics k{};
    k.Valid = true;
    k.SpeedCmS = speed;
    k.AccelerationCmS2 = {0.0, 0.0};
    k.YawRateRadS = 0.0;
    k.SlipAngleRadians = 0.0;
    return k;
}

TelemetryFrameDecision AcceptedDecision()
{
    TelemetryFrameDecision d{};
    d.Accepted = true;
    return d;
}

TrackProjection ValidProjection(double dist)
{
    TrackProjection p{};
    p.Valid = true;
    p.DistanceAlongCm = dist;
    p.SignedLateralCm = 0.0;
    return p;
}

void TestReplayDiscontinuityDoesNotPolluteMaxDelta()
{
    ReplayRecorder recorder;
    ReplaySettings settings{};
    settings.MaximumSampleSpacingSeconds = 0.10;
    settings.MinimumSampleSpacingSeconds = 0.005;
    settings.RetainOnSegmentReset = true;
    Require(recorder.Configure(settings), "replay recorder must configure");

    const auto dec = AcceptedDecision();
    const auto mot = MakeMotion();

    auto r1 = recorder.Observe(MakeFrame(1, 10, 1, 1.00, 0.0), dec, mot, ValidProjection(0.0));
    Require(r1.Accepted, "frame 1 accepted");
    auto r2 = recorder.Observe(MakeFrame(1, 10, 2, 1.02, 40.0), dec, mot, ValidProjection(40.0));
    Require(r2.Accepted && !r2.NewSegment, "frame 2 continuous");

    // 12.5-second pause discontinuity starts a new segment and must NOT pollute
    // LargestAcceptedFrameDeltaSeconds with 12.5s.
    auto r3 = recorder.Observe(MakeFrame(1, 10, 3, 13.52, 80.0), dec, mot, ValidProjection(80.0));
    Require(r3.Accepted && r3.NewSegment, "frame 3 after pause starts new segment");
    Require(recorder.Statistics().GapResets == 1, "gap reset counter incremented");
    Require(recorder.Statistics().LargestAcceptedFrameDeltaSeconds <= 0.025,
            "discontinuous pause gap must not pollute LargestAcceptedFrameDeltaSeconds");

    // Backwards time and duplicate frame ordinal must be rejected cleanly.
    auto rBack = recorder.Observe(MakeFrame(1, 10, 4, 13.50, 90.0), dec, mot, ValidProjection(90.0));
    Require(!rBack.Accepted && rBack.Status == ReplayFrameStatus::BackwardsFrame,
            "backwards monotonic timestamp must be rejected");
    auto rDup = recorder.Observe(MakeFrame(1, 10, 3, 13.54, 100.0), dec, mot, ValidProjection(100.0));
    Require(!rDup.Accepted && rDup.Status == ReplayFrameStatus::DuplicateFrame,
            "duplicate frame ordinal must be rejected");
}

void TestReplaySessionResetPreservesIdentityCounters()
{
    ReplayRecorder recorder;
    ReplaySettings settings{};
    settings.RetainOnSegmentReset = false;
    Require(recorder.Configure(settings), "configure with RetainOnSegmentReset=false");

    const auto dec = AcceptedDecision();
    const auto mot = MakeMotion();

    Require(recorder.Observe(MakeFrame(100, 1, 1, 1.00, 0.0), dec, mot, ValidProjection(0.0)).Accepted,
            "session 100 frame 1 accepted");
    Require(recorder.Observe(MakeFrame(100, 1, 2, 1.02, 40.0), dec, mot, ValidProjection(40.0)).Accepted,
            "session 100 frame 2 accepted");

    // Switch session with RetainOnSegmentReset=false: buffer clears to 1 sample,
    // but IdentityChanges and Received counters must remain accurate.
    auto rNew = recorder.Observe(MakeFrame(200, 1, 1, 0.50, 0.0), dec, mot, ValidProjection(0.0));
    Require(rNew.Accepted && rNew.NewSegment, "new session frame accepted as new segment");
    Require(recorder.Statistics().IdentityChanges == 1,
            "IdentityChanges must be preserved when RetainOnSegmentReset is false");
    Require(recorder.Statistics().Received == 3,
            "Received counter must remain monotonic across session reset");
}

void TestRaceProgressReliabilityAndRestart()
{
    latebrake::RaceProgress race(4, 2);

    // Reject non-finite / negative / zero time advances and out-of-order checkpoints.
    race.Advance(std::numeric_limits<double>::quiet_NaN());
    race.Advance(-1.0);
    race.Advance(0.0);
    Require(race.GetElapsedSeconds() == 0.0, "invalid advances must not move race clock");
    Require(!race.PassCheckpoint(1), "skipping checkpoint 0 must be rejected");
    Require(!race.PassCheckpoint(-1), "negative checkpoint must be rejected");
    Require(!race.AddTimePenalty(-2.0), "negative penalty must be rejected");
    Require(!race.AddTimePenalty(std::numeric_limits<double>::infinity()),
            "infinite penalty must be rejected");

    // Complete Lap 1 with a 2.0s recovery penalty in sector 2.
    race.Advance(10.0);
    Require(race.PassCheckpoint(0), "lap 1 cp 0");
    race.Advance(11.0);
    Require(race.PassCheckpoint(1), "lap 1 cp 1");
    race.Advance(12.0);
    Require(race.AddTimePenalty(2.0), "valid 2.0s penalty");
    Require(race.PassCheckpoint(2), "lap 1 cp 2");
    race.Advance(9.0);
    Require(race.PassCheckpoint(3), "lap 1 cp 3 completes lap 1");

    Require(race.GetCompletedLaps() == 1, "completed lap 1");
    Require(race.GetActiveTimedLapCount() == 1, "lap 1 had active clock evidence");
    Require(std::abs(race.GetLastLapSeconds() - 44.0) < 1.0e-9, "lap 1 duration includes penalty");
    Require(std::abs(race.GetLastLapPenaltySeconds() - 2.0) < 1.0e-9, "lap 1 penalty attribution");
    Require(race.GetCurrentLapPenaltySeconds() == 0.0,
            "lap 2 must start with zero carried penalty attribution");

    // Complete Lap 2 cleanly to finish race.
    for (int cp = 0; cp < 4; ++cp)
    {
        race.Advance(9.5);
        Require(race.PassCheckpoint(cp), "lap 2 checkpoint");
    }
    Require(race.IsFinished(), "race must be finished after 2 laps");
    Require(!race.PassCheckpoint(0), "finished race must reject further checkpoints");
    Require(!race.AddTimePenalty(1.0), "finished race must reject further penalties");

    const double finishElapsed = race.GetElapsedSeconds();
    race.Advance(5.0);
    Require(race.GetElapsedSeconds() == finishElapsed,
            "finished race clock must remain frozen on further Advance calls");

    // Restart cleanly.
    race.Reset();
    Require(!race.IsFinished() && race.GetCompletedLaps() == 0 &&
            race.GetElapsedSeconds() == 0.0 && race.GetTimePenaltyCount() == 0,
            "Reset must cleanly restore initial running state");
}
} // namespace

int main()
{
    TestReplayDiscontinuityDoesNotPolluteMaxDelta();
    TestReplaySessionResetPreservesIdentityCounters();
    TestRaceProgressReliabilityAndRestart();
    return 0;
}
