#include "PhysicalRaceTelemetryTestFixtures.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>

using namespace latebrake::racecraft::telemetry;
using namespace latebrake::racecraft::telemetry::test;

static void IdentityValidationMatrix()
{
    const auto base = MakeCar(0, 0.0, 0.0, 3000.0);
    Require(ValidIdentity(base.Identity),
            "fixture identity is valid");

    auto car = base;
    car.Identity.Session = 0;
    Require(!ValidIdentity(car.Identity),
            "zero session identity rejected");

    car = base;
    car.Identity.SessionRevision = 0;
    Require(!ValidIdentity(car.Identity),
            "zero session revision rejected");

    car = base;
    car.Identity.Actor = 0;
    Require(!ValidIdentity(car.Identity),
            "zero actor identity rejected");

    car = base;
    car.Identity.Frame = 0;
    Require(!ValidIdentity(car.Identity),
            "zero frame identity rejected");

    car = base;
    car.Identity.Slot = -1;
    Require(!ValidIdentity(car.Identity),
            "negative fleet slot rejected");

    car = base;
    car.Identity.Slot = FleetSize;
    Require(!ValidIdentity(car.Identity),
            "out-of-range fleet slot rejected");

    car = base;
    car.Identity.EngineObserved = false;
    Require(!ValidIdentity(car.Identity),
            "non-engine-observed identity rejected");

    car = base;
    car.Identity.BodySimulating = false;
    Require(!ValidIdentity(car.Identity),
            "non-simulating body identity rejected");

    car = base;
    car.Identity.OriginalTrack = false;
    Require(!ValidIdentity(car.Identity),
            "non-original-track identity rejected");
}

static void CarValidationMatrix()
{
    TelemetrySettings settings;
    const auto base = MakeCar(0, 0.0, 0.0, 3000.0);
    Require(ValidCarSample(base, settings),
            "fixture car sample valid");

    auto car = base;
    car.PositionCm.X = std::numeric_limits<double>::quiet_NaN();
    Require(!ValidCarSample(car, settings),
            "nonfinite position rejected");

    car = base;
    car.VelocityCmS.X = std::numeric_limits<double>::infinity();
    Require(!ValidCarSample(car, settings),
            "nonfinite velocity rejected");

    car = base;
    car.VelocityCmS.X = settings.MaximumVehicleSpeedCmS + 1.0;
    Require(!ValidCarSample(car, settings),
            "overspeed sample rejected");

    car = base;
    car.HeadingRadians = Pi + 0.01;
    Require(!ValidCarSample(car, settings),
            "unnormalized heading rejected");

    car = base;
    car.TrackDistanceCm = -1.0;
    Require(!ValidCarSample(car, settings),
            "negative track progress rejected");

    car = base;
    car.TrackLateralOffsetCm = settings.MaximumRoadLateralOffsetCm + 1.0;
    Require(!ValidCarSample(car, settings),
            "out-of-bounds lateral track offset rejected");

    car = base;
    car.HalfLengthCm = settings.MinimumHalfLengthCm - 1.0;
    Require(!ValidCarSample(car, settings),
            "too-small chassis half length rejected");

    car = base;
    car.HalfLengthCm = settings.MaximumHalfLengthCm + 1.0;
    Require(!ValidCarSample(car, settings),
            "too-large chassis half length rejected");

    car = base;
    car.HalfWidthCm = settings.MinimumHalfWidthCm - 1.0;
    Require(!ValidCarSample(car, settings),
            "too-small chassis half width rejected");

    car = base;
    car.HalfWidthCm = settings.MaximumHalfWidthCm + 1.0;
    Require(!ValidCarSample(car, settings),
            "too-large chassis half width rejected");

    car = base;
    car.SensorConfidence = settings.MinimumConfidence - 0.01;
    Require(!ValidCarSample(car, settings),
            "below-threshold confidence rejected");

    car = base;
    car.SensorConfidence = 1.01;
    Require(!ValidCarSample(car, settings),
            "confidence above one rejected");

    car = base;
    car.Throttle = -0.01;
    Require(!ValidCarSample(car, settings),
            "negative throttle rejected");

    car = base;
    car.Throttle = 1.01;
    Require(!ValidCarSample(car, settings),
            "throttle above one rejected");

    car = base;
    car.Brake = -0.01;
    Require(!ValidCarSample(car, settings),
            "negative brake rejected");

    car = base;
    car.Brake = 1.01;
    Require(!ValidCarSample(car, settings),
            "brake above one rejected");

    car = base;
    car.Steering = -1.01;
    Require(!ValidCarSample(car, settings),
            "steering below minus one rejected");

    car = base;
    car.Steering = 1.01;
    Require(!ValidCarSample(car, settings),
            "steering above one rejected");

    car = base;
    car.OriginalCollisionBody = false;
    Require(!ValidCarSample(car, settings),
            "non-original collision body rejected");

    car = base;
    car.OriginalPavement = false;
    Require(!ValidCarSample(car, settings),
            "non-original pavement evidence rejected");

    car = base;
    car.LiveVelocityQualified = false;
    Require(!ValidCarSample(car, settings),
            "unqualified live velocity rejected");
}

static void FrameValidationMatrix()
{
    const auto base = MakeFrame();
    Require(ValidFrame(base),
            "fixture frame valid");

    auto frame = base;
    frame.PhysicsClockSeconds = -0.1;
    Require(!ValidFrame(frame),
            "negative physics clock rejected");

    frame = base;
    frame.DeltaSeconds = 0.0;
    Require(!ValidFrame(frame),
            "zero frame duration rejected");

    frame = base;
    frame.DeltaSeconds = 0.126;
    Require(!ValidFrame(frame),
            "overlong frame duration rejected");

    frame = base;
    frame.OriginalCircuitConfirmed = false;
    Require(!ValidFrame(frame),
            "unconfirmed original circuit rejected");

    frame = base;
    frame.SixCarRosterAuthenticated = false;
    Require(!ValidFrame(frame),
            "unauthenticated six-car roster rejected");

    frame = base;
    frame.OriginalTrackCollisionReady = false;
    Require(!ValidFrame(frame),
            "unqualified track collision rejected");

    frame = base;
    frame.EngineCommandIssuedByObserver = true;
    Require(!ValidFrame(frame),
            "observer engine command invalidates frame");

    frame = base;
    frame.OfficialRaceResultModifiedByObserver = true;
    Require(!ValidFrame(frame),
            "observer result mutation invalidates frame");

    frame = base;
    frame.Cars[1].Identity.Actor = frame.Cars[0].Identity.Actor;
    Require(!ValidFrame(frame),
            "duplicate actor identities rejected");

    frame = base;
    frame.Cars[1].Identity.Slot = 0;
    Require(!ValidFrame(frame),
            "duplicate logical slots rejected");

    frame = base;
    ++frame.Cars[4].Identity.Frame;
    Require(!ValidFrame(frame),
            "mixed engine frame identities rejected");

    frame = base;
    ++frame.Cars[2].Identity.SessionRevision;
    Require(!ValidFrame(frame),
            "mixed session revision rejected");

    frame = base;
    ++frame.Cars[3].Identity.Session;
    Require(!ValidFrame(frame),
            "mixed session identity rejected");
}

static void ContinuityClockGuards()
{
    auto earlier = MakeFrame();
    auto later = earlier;
    Advance(later);
    Require(ContiguousFrame(earlier, later),
            "normal consecutive frame is contiguous");

    auto invalid = later;
    invalid.PhysicsClockSeconds = earlier.PhysicsClockSeconds;
    Require(!ContiguousFrame(earlier, invalid),
            "non-advancing clock rejected");

    invalid = later;
    invalid.PhysicsClockSeconds += 0.05;
    Require(!ContiguousFrame(earlier, invalid),
            "clock interval inconsistent with delta rejected");

    invalid = later;
    for (auto& car : invalid.Cars)
    {
        ++car.Identity.Frame;
    }
    Require(!ContiguousFrame(earlier, invalid),
            "missing engine frame rejected by continuity");

    invalid = later;
    ChangeRoster(invalid, 5);
    Require(!ContiguousFrame(earlier, invalid),
            "changed roster rejected by continuity");

    invalid = later;
    ChangeSession(invalid);
    Require(!ContiguousFrame(earlier, invalid),
            "changed session rejected by continuity");
}

static void ContinuityMotionGuards()
{
    auto earlier = MakeFrame();
    auto later = earlier;
    Advance(later);

    auto invalid = later;
    invalid.Cars[0].PositionCm.X += 1000.0;
    invalid.Cars[0].TrackDistanceCm += 1000.0;
    Require(!ContiguousFrame(earlier, invalid),
            "implausible chassis teleport rejected");

    invalid = later;
    invalid.Cars[0].VelocityCmS.X += 1000.0;
    Require(!ContiguousFrame(earlier, invalid),
            "excess acceleration rejected");

    invalid = later;
    invalid.Cars[0].HeadingRadians = NormalizeAngle(
        earlier.Cars[0].HeadingRadians + 1.2);
    Require(!ContiguousFrame(earlier, invalid),
            "excess heading rate rejected");

    invalid = later;
    invalid.Cars[0].PositionCm.X += 100.0;
    invalid.Cars[0].TrackDistanceCm += 100.0;
    Require(ContiguousFrame(earlier, invalid),
            "bounded source pose uncertainty remains accepted");
}

static void PairMetricSymmetryAndSafety()
{
    const auto reviewed = ReviewFrame(MakeFollowingRiskFrame());
    Require(reviewed.Valid,
            "pair regression fixture valid");
    const auto first = PairForSlots(reviewed, 0, 1);
    const auto reverse = PairForSlots(reviewed, 1, 0);
    Require(first.has_value() && reverse.has_value(),
            "pair lookup accepts either slot order");
    Require(first->Valid && reverse->Valid,
            "pair lookups produce valid physical metrics");
    Require(first->FirstSlot == reverse->FirstSlot &&
            first->SecondSlot == reverse->SecondSlot,
            "pair storage remains canonical regardless lookup order");
    Require(first->FollowingGapWarning,
            "following-risk fixture retains warning");
    Require(!first->Overlapping,
            "following-risk fixture does not claim collision");
    Require(first->ClosingSpeedCmS > 0.0,
            "following-risk fixture has positive closing speed");
    Require(Finite(first->TimeToContactSeconds),
            "closing same-lane pair has finite TTC");
    Require(!PairForSlots(reviewed, -1, 0).has_value(),
            "negative pair slot rejected");
    Require(!PairForSlots(reviewed, 0, FleetSize).has_value(),
            "out-of-range pair slot rejected");
    Require(!PairForSlots(reviewed, 2, 2).has_value(),
            "same-car pair rejected");
}

static void HistoryFaultIsolation()
{
    PhysicalRaceTelemetryHistory history;
    Require(history.Configure({}),
            "fault-isolation history configures");
    auto frame = MakeFrame();
    Require(history.Append(frame) == HistoryFault::None,
            "fault-isolation baseline accepted");

    auto stale = frame;
    Require(history.Append(stale) == HistoryFault::StaleFrame,
            "stale frame reported explicitly");
    Require(history.Size() == 1,
            "stale frame does not enter history");

    auto missing = frame;
    Advance(missing);
    Advance(missing);
    Require(history.Append(missing) == HistoryFault::MissingFrame,
            "missing frame reported explicitly");
    Require(history.Size() == 1,
            "missing frame does not enter history");

    auto clock = frame;
    Advance(clock);
    clock.PhysicsClockSeconds += 0.05;
    Require(history.Append(clock) == HistoryFault::ClockMismatch,
            "clock mismatch reported explicitly");
    Require(history.Size() == 1,
            "clock mismatch does not enter history");

    auto discontinuous = frame;
    Advance(discontinuous);
    discontinuous.Cars[0].PositionCm.X += 1000.0;
    discontinuous.Cars[0].TrackDistanceCm += 1000.0;
    Require(history.Append(discontinuous) == HistoryFault::DiscontinuousPhysics,
            "teleport discontinuity reported explicitly");
    Require(history.Size() == 1,
            "discontinuous physics does not enter history");

    Advance(frame);
    Require(history.Append(frame) == HistoryFault::None,
            "valid continuation accepted after rejected copies");
    Require(history.Size() == 2,
            "valid history continuity survives rejected copies");
    Require(history.Rejected() == 4,
            "history counts each rejected source once");
}

static void ExactInteriorClockRegression()
{
    auto history = BuildStableHistory(20);
    for (std::size_t index = 1; index + 1 < history.Size(); ++index)
    {
        const auto* source = history.OldestFirst(index);
        Require(source,
                "interior source frame exists");
        const auto sample = history.SampleAtClock(
            source->Source.PhysicsClockSeconds);
        Require(sample.has_value() && sample->Valid,
                "exact interior clock returns valid sample");
        const auto frameNumber = source->Source.Cars.front().Identity.Frame;
        Require(sample->EarlierFrame == frameNumber &&
                sample->LaterFrame == frameNumber,
                "exact interior clock preserves exact engine frame identity");
        Require(!sample->Interpolated,
                "exact interior clock does not masquerade as interpolation");
    }
}

static void InterpolationBoundaryRegression()
{
    auto history = BuildStableHistory(10);
    for (std::size_t index = 0; index + 1 < history.Size(); ++index)
    {
        const auto* earlier = history.OldestFirst(index);
        const auto* later = history.OldestFirst(index + 1);
        Require(earlier && later,
                "interpolation boundary source pair exists");
        const double midpoint = 0.5 * (
            earlier->Source.PhysicsClockSeconds +
            later->Source.PhysicsClockSeconds);
        const auto sample = history.SampleAtClock(midpoint);
        Require(sample.has_value() && sample->Valid,
                "midpoint interpolation valid");
        Require(sample->Interpolated,
                "midpoint reports interpolation");
        Require(sample->EarlierFrame ==
                earlier->Source.Cars.front().Identity.Frame,
                "midpoint records earlier source frame");
        Require(sample->LaterFrame ==
                later->Source.Cars.front().Identity.Frame,
                "midpoint records later source frame");
        Require(std::abs(sample->Alpha - 0.5) < 1.0e-9,
                "midpoint interpolation alpha is one half");
    }
}

static void AnalyzerInvalidFrameGuards()
{
    auto frame = MakeFrame();
    frame.EngineCommandIssuedByObserver = true;

    PhysicalRaceIncidentAnalyzer incidents;
    Require(incidents.Configure({}),
            "invalid-frame incident analyzer configures");
    Require(incidents.Observe(frame) == IncidentFault::InvalidFrame,
            "incident analyzer rejects observer-controlled frame");
    Require(incidents.Size() == 0,
            "rejected incident frame emits no event");

    PhysicalRacePassAnalyzer passes;
    Require(passes.Configure({}, {}),
            "invalid-frame pass analyzer configures");
    Require(!passes.Observe(frame),
            "pass analyzer rejects observer-controlled frame");
    Require(passes.Size() == 0,
            "rejected pass frame emits no event");

    PhysicalRaceTelemetryHistory history;
    Require(history.Configure({}),
            "invalid-frame history configures");
    Require(history.Append(frame) == HistoryFault::InvalidFrame,
            "history rejects observer-controlled frame");
    Require(history.Empty(),
            "invalid frame never enters history");

    Require(DigestFrame(frame) == 0,
            "invalid frame cannot receive evidence digest");
}

static void NonFiniteRegressionMatrix()
{
    auto frame = MakeFrame();
    frame.PhysicsClockSeconds = std::numeric_limits<double>::quiet_NaN();
    Require(!ReviewFrame(frame).Valid,
            "NaN physics clock cannot create reviewed frame");

    frame = MakeFrame();
    frame.DeltaSeconds = std::numeric_limits<double>::infinity();
    Require(!ReviewFrame(frame).Valid,
            "infinite frame duration cannot create reviewed frame");

    frame = MakeFrame();
    frame.Cars[0].TrackLateralOffsetCm =
        std::numeric_limits<double>::quiet_NaN();
    Require(!ReviewFrame(frame).Valid,
            "NaN track offset cannot create reviewed frame");

    frame = MakeFrame();
    frame.Cars[1].SensorConfidence =
        std::numeric_limits<double>::infinity();
    Require(!ReviewFrame(frame).Valid,
            "infinite confidence cannot create reviewed frame");

    frame = MakeFrame();
    frame.Cars[2].Steering =
        std::numeric_limits<double>::quiet_NaN();
    Require(!ReviewFrame(frame).Valid,
            "NaN steering cannot create reviewed frame");

    FrameDelta delta = ReviewFrameDelta(MakeFrame(), MakeFrame());
    Require(!delta.Valid,
            "same source frame cannot produce temporal delta");
}

static void ReadOnlyInvariantsAcrossReviewers()
{
    auto history = BuildStableHistory(20);
    const auto window = history.WholeWindow();
    const auto fleet = history.AnalyzeFleet(window);
    const auto packs = AnalyzePackWindow(history, window);
    const auto health = AnalyzeSessionHealth(history, window);
    const auto consistency = AnalyzeFleetConsistency(history, window);
    const auto order = AnalyzeObservedOrderWindow(history, window);
    const auto pace = AnalyzeFleetPaceTrend(history, window);
    const auto quality = AnalyzeSessionTelemetryQuality(history, window);
    const auto evidence = BuildEvidenceManifest(history, window);

    Require(fleet.Valid && fleet.OfficialRaceStateUntouched &&
            fleet.EngineControlUntouched,
            "fleet review is read-only");
    Require(packs.Valid,
            "pack review valid under read-only source");
    Require(health.Valid && health.ObserverReadOnly,
            "health review is read-only");
    Require(consistency.Valid && consistency.ObserverReadOnly,
            "consistency review is read-only");
    Require(order.Valid && order.OfficialClassificationUntouched &&
            order.VehicleControlsUntouched,
            "observed order is non-authoritative");
    Require(pace.Valid && pace.OfficialClassificationUntouched &&
            pace.VehicleControlsUntouched,
            "pace review is non-authoritative");
    Require(quality.Valid && quality.ObserverReadOnly,
            "quality review is read-only");
    Require(evidence.Valid && evidence.ObserverReadOnly,
            "evidence manifest is read-only");
}

int main()
{
    IdentityValidationMatrix();
    CarValidationMatrix();
    FrameValidationMatrix();
    ContinuityClockGuards();
    ContinuityMotionGuards();
    PairMetricSymmetryAndSafety();
    HistoryFaultIsolation();
    ExactInteriorClockRegression();
    InterpolationBoundaryRegression();
    AnalyzerInvalidFrameGuards();
    NonFiniteRegressionMatrix();
    ReadOnlyInvariantsAcrossReviewers();
    std::cout << "PhysicalRaceTelemetryRegression OK\n";
}
