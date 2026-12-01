#include "PhysicalRaceTelemetryTestFixtures.h"
#include <array>
#include <cmath>
#include <iostream>
#include <limits>

using namespace latebrake::racecraft::telemetry;
using namespace latebrake::racecraft::telemetry::test;

static void VectorAndAngleMath()
{
    Require(Finite(1.0) && !Finite(std::numeric_limits<double>::infinity()),
            "finite scalar guard distinguishes infinity");
    const Vec2 a{3.0, 4.0};
    const Vec2 b{1.0, -2.0};
    Require(std::abs(Length(a) - 5.0) < 1.0e-9,
            "vector length uses Euclidean norm");
    Require(std::abs(Dot(a, b) + 5.0) < 1.0e-9,
            "dot product remains deterministic");
    Require(std::abs(Cross(a, b) + 10.0) < 1.0e-9,
            "2D cross product remains deterministic");
    Require(std::abs(Distance(a, b) - std::sqrt(40.0)) < 1.0e-9,
            "distance is derived from coordinate delta");
    const auto normalized = Normalize(a);
    Require(std::abs(Length(normalized) - 1.0) < 1.0e-9,
            "nonzero vector normalization returns unit vector");
    Require(Length(Normalize({})) == 0.0,
            "zero vector normalization stays zero");
    Require(std::abs(AngleDelta(Pi - 0.1, -Pi + 0.1) - 0.2) < 1.0e-9,
            "angle delta crosses signed pi seam continuously");
    Require(std::abs(LerpAngle(Pi - 0.1, -Pi + 0.1, 0.5) - Pi) < 1.0e-6 ||
            std::abs(LerpAngle(Pi - 0.1, -Pi + 0.1, 0.5) + Pi) < 1.0e-6,
            "angle interpolation chooses shortest seam path");
    Require(NormalizeAngle(3.0 * Pi) == Pi &&
            NormalizeAngle(-3.0 * Pi) == -Pi,
            "constant-time wrapping preserves signed pi boundary");
    Require(NormalizeAngle(std::numeric_limits<double>::infinity()) == 0.0 &&
            NormalizeAngle(std::numeric_limits<double>::quiet_NaN()) == 0.0,
            "invalid heading still collapses to neutral before review");
    const std::array<double, 8> extremeAngles{
        1.0e17, -1.0e17, 1.0e100, -1.0e100,
        std::numeric_limits<double>::max(),
        -std::numeric_limits<double>::max(),
        2048.0 * Pi, -2048.0 * Pi};
    for (double angle : extremeAngles)
    {
        const double reduced = NormalizeAngle(angle);
        Require(Finite(reduced) && reduced >= -Pi && reduced <= Pi,
                "very large finite headings normalize in bounded time");
        Require(NormalizeAngle(reduced) == reduced,
                "normalized heading is idempotent");
    }
    Require(std::abs(std::abs(NormalizeAngle(13.0 * Pi)) - Pi) < 1.0e-9,
            "finite multi-turn wrap preserves equivalent heading");
}

static void SettingsValidation()
{
    TelemetrySettings settings;
    Require(ValidTelemetrySettings(settings),
            "default telemetry settings are bounded and valid");
    auto bad = settings;
    bad.MaximumFrameSeconds = 0.0;
    Require(!ValidTelemetrySettings(bad),
            "zero frame duration is rejected");
    bad = settings;
    bad.MaximumClockSkewSeconds = 2.0;
    Require(!ValidTelemetrySettings(bad),
            "clock skew cannot exceed frame bound");
    bad = settings;
    bad.MaximumVehicleSpeedCmS = -1.0;
    Require(!ValidTelemetrySettings(bad),
            "negative speed envelope is rejected");
    bad = settings;
    bad.MinimumConfidence = 1.1;
    Require(!ValidTelemetrySettings(bad),
            "confidence above one is rejected");
    bad = settings;
    bad.MaximumRoadLateralOffsetCm =
        std::numeric_limits<double>::quiet_NaN();
    Require(!ValidTelemetrySettings(bad),
            "nonfinite road envelope is rejected");
    bad = settings;
    bad.MinimumHalfLengthCm = 700.0;
    Require(!ValidTelemetrySettings(bad),
            "minimum body length cannot exceed maximum");
    bad = settings;
    bad.MinimumHalfWidthCm = 400.0;
    Require(!ValidTelemetrySettings(bad),
            "minimum body width cannot exceed maximum");
    bad = settings;
    bad.FollowingGapWarningCm = 0.0;
    Require(!ValidTelemetrySettings(bad),
            "following warning distance must be positive");
    bad = settings;
    bad.MinimumClosingSpeedCmS = -0.1;
    Require(!ValidTelemetrySettings(bad),
            "negative minimum closing speed is rejected");
}

static void IdentityAndCarValidation()
{
    auto frame = MakeFrame();
    const auto& car = frame.Cars[0];
    Require(ValidIdentity(car.Identity),
            "fixture car has source-qualified identity");
    Require(ValidCarSample(car),
            "fixture car has source-qualified physical sample");
    auto invalid = car;
    invalid.Identity.Actor = 0;
    Require(!ValidIdentity(invalid.Identity) && !ValidCarSample(invalid),
            "zero actor cannot impersonate physical participant");
    invalid = car;
    invalid.Identity.Slot = FleetSize;
    Require(!ValidCarSample(invalid),
            "out-of-range fleet slot is rejected");
    invalid = car;
    invalid.PositionCm.X = std::numeric_limits<double>::quiet_NaN();
    Require(!ValidCarSample(invalid),
            "nonfinite chassis position is rejected");
    invalid = car;
    invalid.VelocityCmS = {50000.0, 0.0};
    Require(!ValidCarSample(invalid),
            "speed beyond physical review envelope is rejected");
    invalid = car;
    invalid.SensorConfidence = 0.4;
    Require(!ValidCarSample(invalid),
            "low-confidence sensor sample is rejected");
    invalid = car;
    invalid.HalfLengthCm = 10.0;
    Require(!ValidCarSample(invalid),
            "implausibly tiny body length is rejected");
    invalid = car;
    invalid.HalfWidthCm = 1000.0;
    Require(!ValidCarSample(invalid),
            "implausibly wide body is rejected");
    invalid = car;
    invalid.TrackLateralOffsetCm = 5000.0;
    Require(!ValidCarSample(invalid),
            "sample outside authored road envelope is rejected");
    invalid = car;
    invalid.Throttle = 1.1;
    Require(!ValidCarSample(invalid),
            "throttle above normalized range is rejected");
    invalid = car;
    invalid.Brake = -0.1;
    Require(!ValidCarSample(invalid),
            "negative brake input is rejected");
    invalid = car;
    invalid.Steering = 2.0;
    Require(!ValidCarSample(invalid),
            "steering beyond normalized range is rejected");
    invalid = car;
    invalid.OriginalCollisionBody = false;
    Require(!ValidCarSample(invalid),
            "non-original collision body cannot qualify telemetry");
    invalid = car;
    invalid.OriginalPavement = false;
    Require(!ValidCarSample(invalid),
            "non-original pavement evidence cannot qualify telemetry");
    invalid = car;
    invalid.LiveVelocityQualified = false;
    Require(!ValidCarSample(invalid),
            "unqualified velocity source cannot qualify telemetry");
}

static void FrameValidation()
{
    auto frame = MakeFrame();
    Require(ValidFrame(frame),
            "six distinct physical cars form valid telemetry frame");
    Require(ActorRoster(frame)[0] == 90000u &&
            ActorRoster(frame)[5] == 90005u,
            "roster captures stable source actor identities");
    auto invalid = frame;
    invalid.DeltaSeconds = 0.0;
    Require(!ValidFrame(invalid),
            "zero delta frame rejected");
    invalid = frame;
    invalid.PhysicsClockSeconds = -1.0;
    Require(!ValidFrame(invalid),
            "negative source clock rejected");
    invalid = frame;
    invalid.SixCarRosterAuthenticated = false;
    Require(!ValidFrame(invalid),
            "unauthenticated six-car roster rejected");
    invalid = frame;
    invalid.OriginalCircuitConfirmed = false;
    Require(!ValidFrame(invalid),
            "unknown circuit source rejected");
    invalid = frame;
    invalid.OriginalTrackCollisionReady = false;
    Require(!ValidFrame(invalid),
            "missing original collision evidence rejected");
    invalid = frame;
    invalid.EngineCommandIssuedByObserver = true;
    Require(!ValidFrame(invalid),
            "observer-issued engine command invalidates read-only evidence");
    invalid = frame;
    invalid.OfficialRaceResultModifiedByObserver = true;
    Require(!ValidFrame(invalid),
            "observer-modified official result invalidates evidence");
    invalid = frame;
    invalid.Cars[2].Identity.Actor = invalid.Cars[1].Identity.Actor;
    Require(!ValidFrame(invalid),
            "duplicate actor identity is rejected");
    invalid = frame;
    invalid.Cars[3].Identity.Frame += 1;
    Require(!ValidFrame(invalid),
            "mixed source frame numbers are rejected");
    invalid = frame;
    invalid.Cars[4].Identity.SessionRevision += 1;
    Require(!ValidFrame(invalid),
            "mixed session revision is rejected");
}

static void PairClassification()
{
    auto frame = MakeSeparatedFrame();
    auto pair = ReviewPair(frame.Cars[0], frame.Cars[1]);
    Require(pair.Valid && !pair.Overlapping && !pair.NearMiss &&
            !pair.SideBySide,
            "widely separated cars have no proximity incident");
    frame = MakeContactFrame();
    pair = ReviewPair(frame.Cars[0], frame.Cars[1]);
    Require(pair.Valid && pair.Overlapping &&
            pair.LongitudinalClearanceCm < 0.0 &&
            pair.LateralClearanceCm < 0.0,
            "physical body overlap is derived from measured geometry");
    frame = MakeNearMissFrame();
    pair = ReviewPair(frame.Cars[0], frame.Cars[1]);
    Require(pair.Valid && pair.NearMiss && !pair.Overlapping,
            "small positive two-axis clearance is near miss not collision");
    frame = MakeFollowingRiskFrame();
    pair = ReviewPair(frame.Cars[0], frame.Cars[1]);
    Require(pair.Valid && pair.FollowingGapWarning &&
            pair.ClosingSpeedCmS > 1000.0 &&
            Finite(pair.TimeToContactSeconds),
            "fast closing same-lane gap exposes following risk and TTC");
    frame = MakeSideBySideFrame();
    pair = ReviewPair(frame.Cars[0], frame.Cars[1]);
    Require(pair.Valid && pair.SideBySide,
            "lateral adjacent cars are classified side by side");
    Require(PairIndex(0, 1) == PairIndex(1, 0),
            "pair index is symmetric");
    Require(PairIndex(0, 5) >= 0 && PairIndex(4, 5) == PairCount - 1,
            "all fifteen fleet pairs have deterministic indices");
    Require(PairIndex(2, 2) == -1 && PairIndex(-1, 2) == -1,
            "invalid pair coordinates are rejected");
}

static void ReviewedFrameAggregation()
{
    auto frame = MakeNearMissFrame();
    const auto reviewed = ReviewFrame(frame);
    Require(reviewed.Valid && reviewed.NearMissPairs >= 1 &&
            reviewed.OverlappingPairs == 0,
            "frame review aggregates pair proximity state");
    Require(reviewed.MeanSpeedCmS > 0.0 &&
            reviewed.MaximumSpeedCmS >= reviewed.MeanSpeedCmS,
            "frame review aggregates physical speed statistics");
    Require(reviewed.MinimumConfidence >= 0.99,
            "frame review retains minimum source confidence");
    Require(reviewed.FleetSpreadCm > 0.0,
            "frame review measures track-distance fleet spread");
    const auto selected = PairForSlots(reviewed, 0, 1);
    Require(selected.has_value() && selected->NearMiss,
            "pair lookup returns reviewed pair by fleet slots");
    Require(!PairForSlots(reviewed, 0, 0).has_value(),
            "pair lookup rejects identical slot");
    Require(SlotForActor(frame, frame.Cars[3].Identity.Actor).value_or(-1) == 3,
            "actor lookup returns source fleet slot");
    Require(!SlotForActor(frame, 9999999u).has_value(),
            "unknown actor cannot map into roster");
}

static void ContinuityAndDelta()
{
    auto first = MakeFrame();
    auto second = first;
    Advance(second);
    Require(SameFrameEpoch(first, second) && SameRoster(first, second),
            "consecutive physical frames retain epoch and roster");
    Require(ContiguousFrame(first, second),
            "bounded actual movement forms continuous physics frame");
    const auto delta = ReviewFrameDelta(first, second);
    Require(delta.Valid && std::abs(delta.IntervalSeconds - 0.1) < 1.0e-9 &&
            delta.FleetMeanAccelerationCmS2 < 1.0e-6,
            "constant velocity frame delta has near-zero acceleration");
    auto acceleration = first;
    AdvanceWithAcceleration(acceleration, 0, 1000.0);
    const auto accelerated = ReviewFrameDelta(first, acceleration);
    Require(accelerated.Valid &&
            accelerated.LongitudinalAccelerationCmS2[0] > 900.0 &&
            accelerated.LongitudinalAccelerationCmS2[0] < 1100.0,
            "measured velocity change yields bounded longitudinal acceleration");
    auto bad = second;
    bad.Cars[0].PositionCm.X += 5000.0;
    bad.Cars[0].TrackDistanceCm += 5000.0;
    Require(!ContiguousFrame(first, bad),
            "teleport-sized position discontinuity is rejected");
    bad = second;
    bad.Cars[0].VelocityCmS.X += 5000.0;
    Require(!ContiguousFrame(first, bad),
            "implausible one-frame acceleration is rejected");
    bad = second;
    bad.Cars[0].HeadingRadians = 2.0;
    Require(!ContiguousFrame(first, bad),
            "implausible one-frame heading rate is rejected");
    bad = second;
    bad.PhysicsClockSeconds += 1.0;
    Require(!ContiguousFrame(first, bad),
            "large source clock gap is rejected");
}

static void Interpolation()
{
    auto first = MakeFrame();
    auto second = first;
    Advance(second);
    const auto midpoint = InterpolateFrame(first, second, 10.05);
    Require(midpoint.Valid && midpoint.Interpolated &&
            std::abs(midpoint.Alpha - 0.5) < 1.0e-9,
            "clock midpoint produces interpolated frame");
    Require(std::abs(midpoint.Source.Cars[0].PositionCm.X - 165.0) < 1.0e-6,
            "interpolation uses measured endpoints for chassis pose");
    Require(!InterpolateFrame(first, second, 9.0).Valid,
            "interpolation before source range is rejected");
    Require(!InterpolateFrame(first, second, 11.0).Valid,
            "interpolation after source range is rejected");
}

static void Statistics()
{
    RunningStats running;
    Require(running.Observe(1.0) && running.Observe(2.0) && running.Observe(3.0),
            "running statistics accept finite observations");
    Require(running.Valid() && std::abs(running.Mean - 2.0) < 1.0e-9 &&
            std::abs(running.Variance() - 1.0) < 1.0e-9,
            "Welford running mean and sample variance are correct");
    Require(!running.Observe(std::numeric_limits<double>::quiet_NaN()),
            "running statistics reject nonfinite observation");
    WeightedStats weighted;
    Require(weighted.Observe(10.0, 1.0) && weighted.Observe(20.0, 3.0),
            "weighted statistics accept positive weights");
    Require(weighted.Valid() && std::abs(weighted.Mean() - 17.5) < 1.0e-9,
            "weighted mean follows source duration");
    Require(!weighted.Observe(4.0, 0.0),
            "zero-weight observation is rejected");
}

int main()
{
    VectorAndAngleMath();
    SettingsValidation();
    IdentityAndCarValidation();
    FrameValidation();
    PairClassification();
    ReviewedFrameAggregation();
    ContinuityAndDelta();
    Interpolation();
    Statistics();
    std::cout << "PhysicalRaceTelemetryCore OK\n";
}
