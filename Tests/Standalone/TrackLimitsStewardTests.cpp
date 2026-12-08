#include "Track/TrackLimitsSteward.h"
#include "Racing/RaceProgress.h"
#include "Track/TrackLimitsFootprint.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using latebrake::CircuitPoint;
using latebrake::TrackLimitsEvent;
using latebrake::TrackLimitsSteward;

constexpr CircuitPoint kRoad{0.0, latebrake::SouthY};
constexpr CircuitPoint kGrass{0.0, 0.0};

void Require(bool condition, const char* reason)
{
    if (!condition)
    {
        std::cerr << "TrackLimitsSteward FAILED: " << reason << '\n';
        std::exit(EXIT_FAILURE);
    }
}

struct Clock final
{
    bool Accept = true;
    int Calls = 0;
    double PenaltiesSeconds = 0.0;
    bool Charge(double seconds)
    {
        ++Calls;
        if (!Accept || seconds != 5.0) return false;
        PenaltiesSeconds += seconds;
        return true;
    }
};

TrackLimitsEvent Frame(TrackLimitsSteward& steward, Clock& clock,
                       CircuitPoint where, double speed = 90.0,
                       double dt = 0.1, bool ready = true,
                       double headingDegrees = 0.0)
{
    return steward.Update(where, headingDegrees, speed, dt, ready,
        [&](double seconds) { return clock.Charge(seconds); });
}

void Rejoin(TrackLimitsSteward& steward, Clock& clock)
{
    bool completed = false;
    for (int i = 0; i < 6; ++i)
    {
        completed |= Frame(steward, clock, kRoad) ==
            TrackLimitsEvent::CleanRejoin;
    }
    Require(completed, "half-second clean rejoin must rearm");
}

void Excursion(TrackLimitsSteward& steward, Clock& clock)
{
    bool warned = false;
    bool recorded = false;
    for (int frame = 0; frame < 17; ++frame)
    {
        auto event = Frame(steward, clock, kGrass);
        warned |= event == TrackLimitsEvent::WarningStarted;
        recorded |= event == TrackLimitsEvent::ViolationRecorded ||
                    event == TrackLimitsEvent::PenaltyApplied ||
                    event == TrackLimitsEvent::PenaltyRefused;
    }
    Require(warned && recorded, "valid moving excursion warns and resolves");
}

void TestThresholdsAndThreeStrikePenalty()
{
    TrackLimitsSteward steward;
    Clock clock;
    for (int i = 0; i < 5; ++i)
        Require(Frame(steward, clock, kGrass) == TrackLimitsEvent::None,
                "no premature warning");
    Require(Frame(steward, clock, kGrass) ==
            TrackLimitsEvent::WarningStarted, "warning starts at 0.6s");
    Require(steward.Snapshot().Warning, "HUD sees warning");
    bool counted = false;
    for (int i = 0; i < 10; ++i)
        counted |= Frame(steward, clock, kGrass) ==
                   TrackLimitsEvent::ViolationRecorded;
    Require(counted && steward.Snapshot().Violations == 1,
            "first excursion registers one violation");
    for (int i = 0; i < 200; ++i) Frame(steward, clock, kGrass);
    Require(steward.Snapshot().Violations == 1 && clock.Calls == 0,
            "remaining on grass cannot farm repeated penalties");
    Rejoin(steward, clock);
    Excursion(steward, clock);
    Require(steward.Snapshot().Violations == 2 && clock.Calls == 0,
            "second strike has no charge");
    Rejoin(steward, clock);
    Excursion(steward, clock);
    Require(steward.Snapshot().Violations == 3 &&
            steward.Snapshot().Penalties == 1 &&
            clock.Calls == 1 && clock.PenaltiesSeconds == 5.0,
            "third strike charges exactly once");
    for (int i = 0; i < 200; ++i) Frame(steward, clock, kGrass);
    Require(clock.Calls == 1, "latch prevents double charge");
    steward.Reset();
    Require(steward.Snapshot().Violations == 0 &&
            steward.Snapshot().Penalties == 0 &&
            !steward.Snapshot().Warning,
            "restart clears the attempt's strike history");
}

void TestFailedPenaltyDoesNotInventCredit()
{
    TrackLimitsSteward steward;
    Clock clock;
    Excursion(steward, clock);
    Rejoin(steward, clock);
    Excursion(steward, clock);
    Rejoin(steward, clock);
    clock.Accept = false;
    Excursion(steward, clock);
    Require(steward.Snapshot().Violations == 2 &&
            steward.Snapshot().Penalties == 0 && clock.Calls == 1,
            "failed race-clock charge cannot record third strike");
    for (int i = 0; i < 30; ++i) Frame(steward, clock, kGrass);
    Require(clock.Calls == 1, "rejected charge cannot run every tick");
    clock.Accept = true;
    Rejoin(steward, clock);
    Excursion(steward, clock);
    Require(steward.Snapshot().Violations == 3 &&
            steward.Snapshot().Penalties == 1 && clock.Calls == 2,
            "subsequent independently qualified excursion can charge");
}

void TestSuspensionInvalidInputAndRejoin()
{
    TrackLimitsSteward steward;
    Clock clock;
    for (int i = 0; i < 10; ++i) Frame(steward, clock, kGrass);
    Require(steward.Snapshot().Warning, "active warning setup");
    Require(Frame(steward, clock, kGrass, 100.0, 0.1, false) ==
            TrackLimitsEvent::Suspended, "pause suspends exposure");
    Require(!steward.Snapshot().Warning &&
            steward.Snapshot().Violations == 0,
            "pause removes warning without inventing strike");
    for (int i = 0; i < 10; ++i) Frame(steward, clock, kGrass, 0.0);
    Require(steward.Snapshot().OffPavementMovingSeconds == 0.0,
            "stationary offroad cannot accrue moving violation");
    for (double dt : {0.0, -0.1, 0.251,
                      std::numeric_limits<double>::infinity(),
                      std::numeric_limits<double>::quiet_NaN()})
        Require(Frame(steward, clock, kGrass, 90.0, dt) ==
                TrackLimitsEvent::Suspended, "bad dt fails closed");
    for (double bad : {std::numeric_limits<double>::infinity(),
                       std::numeric_limits<double>::quiet_NaN()})
    {
        Require(Frame(steward, clock, {bad, 0.0}) ==
                TrackLimitsEvent::Suspended, "bad location fails closed");
        Require(Frame(steward, clock, kGrass, bad) ==
                TrackLimitsEvent::Suspended, "bad velocity fails closed");
    }
    Require(steward.Snapshot().Violations == 0 && clock.Calls == 0,
            "invalid physics cannot issue a time penalty");
    Excursion(steward, clock);
    Frame(steward, clock, kRoad, 90.0, 0.2);
    Frame(steward, clock, kGrass);
    Require(steward.Snapshot().Violations == 1,
            "brief road touch cannot rearm offroad episode");
    Rejoin(steward, clock);
    Excursion(steward, clock);
    Require(steward.Snapshot().Violations == 2,
            "clean rejoin allows separate second offense");
    Require(Frame(steward, clock, kRoad, 90.0, 0.1, false) ==
            TrackLimitsEvent::Suspended,
            "driver switch or focus loss clears accrual");
    Require(steward.Snapshot().Violations == 2,
            "pause and focus preserve recorded strikes");
}

void TestFrameRatesAndReversedTravel()
{
    for (double dt : {1.0/30.0, 1.0/60.0, 1.0/120.0})
    {
        TrackLimitsSteward steward;
        Clock clock;
        int warnings = 0;
        int violations = 0;
        for (int i = 0; i < 300; ++i)
        {
            const TrackLimitsEvent event =
                Frame(steward, clock, kGrass, -85.0, dt);
            warnings += event == TrackLimitsEvent::WarningStarted;
            violations += event == TrackLimitsEvent::ViolationRecorded;
        }
        Require(warnings == 1 && violations == 1 &&
                steward.Snapshot().Violations == 1 && clock.Calls == 0,
                "30/60/120 FPS reverse motion has the same one-strike result");
    }
}
}

void TestWheelProjectionAndTrackLimitsFairness()
{
    using latebrake::ObserveStarterWheelFootprint;
    const auto grid = ObserveStarterWheelFootprint(kRoad, 0.0);
    Require(grid.Valid && grid.WheelsNearPavement == 4 &&
            !grid.FullyOffPavement,
            "all four visual wheels remain on starter asphalt at grid");
    // Southern asphalt north edge is y=-1000; center-only check would
    // wrongly charge a car whose negative-Y wheels still overlap it.
    for (double heading : {0.0, 90.0, 360.0, -720.0})
    {
        const auto shoulder = ObserveStarterWheelFootprint(
            {0.0, -930.0}, heading);
        Require(shoulder.Valid && shoulder.WheelsNearPavement == 2 &&
                !shoulder.FullyOffPavement,
                "same wheel-overlap contract with wrapped/rotated yaw");
    }
    const auto grass = ObserveStarterWheelFootprint({0.0, -830.0}, 0.0);
    Require(grass.Valid && grass.WheelsNearPavement == 0 &&
            grass.FullyOffPavement,
            "all projected wheels must clear road to count exposure");
    const auto rotatedGrass =
        ObserveStarterWheelFootprint({0.0, -800.0}, 90.0);
    Require(rotatedGrass.Valid && rotatedGrass.FullyOffPavement,
            "rotated body must also leave asphalt with all wheels");

    // At the exposed slab end, the old square inflation accepted diagonal
    // offsets even when their Euclidean distance exceeded one tire radius.
    // Exhaust all four outer-corner symmetries, including axial tangency.
    for (const double xSign : {-1.0, 1.0})
        for (const double ySign : {-1.0, 1.0})
        {
            const auto touches = [&](double dx, double dy)
            {
                return latebrake::IsNearStarterRoadTireRadius(
                    {xSign * (4000.0 + dx), ySign * (2600.0 + dy)});
            };
            Require(touches(29.0, 0.0), "axial tire tangency counts as overlap");
            Require(touches(20.0, 20.0), "diagonal disk overlap is retained");
            Require(!touches(21.0, 21.0), "square-only outer-corner contact is rejected");
            for (int dx = 0; dx <= 32; ++dx)
                for (int dy = 0; dy <= 32; ++dy)
                    Require(touches(dx, dy) == (dx * dx + dy * dy <= 29 * 29),
                            "corner samples match the integer squared-distance oracle");
        }
    Require(!latebrake::IsNearStarterRoadTireRadius(
                {std::numeric_limits<double>::max(), 0.0}),
            "finite coordinate extremes cannot create an overlap");

    const double invalid = std::numeric_limits<double>::quiet_NaN();
    const double infinity = std::numeric_limits<double>::infinity();
    for (const double bad : {invalid, infinity})
    {
        Require(!ObserveStarterWheelFootprint(kRoad, bad).Valid,
                "nonfinite heading refuses road judgement");
        Require(!ObserveStarterWheelFootprint({bad, 0.0}, 0.0).Valid,
                "nonfinite actor position refuses road judgement");
    }
    Require(!ObserveStarterWheelFootprint(
                {std::numeric_limits<double>::max(), 0.0}, 0.0).Valid,
            "overflowed wheel projection refuses penalty");

    TrackLimitsSteward referee;
    Clock clock;
    for (int i = 0; i < 80; ++i)
        Require(Frame(referee, clock, {0.0, -930.0}) ==
                TrackLimitsEvent::None,
                "partially paved footprint must never accumulate exposure");
    Require(referee.Snapshot().Violations == 0 &&
            !referee.Snapshot().OffPavement &&
            referee.Snapshot().ProjectedWheelsNearPavement == 2,
            "referee preserves projected wheel contact evidence");
    int warnings = 0;
    for (int i = 0; i < 25; ++i)
        warnings += Frame(referee, clock, {0.0, -830.0}) ==
                    TrackLimitsEvent::WarningStarted;
    Require(warnings == 1 && referee.Snapshot().Violations == 1 &&
            referee.Snapshot().ProjectedWheelsNearPavement == 0,
            "fully off-road footprint triggers exactly one violation");
    Require(Frame(referee, clock, kGrass, 90.0, 0.1, true, invalid) ==
            TrackLimitsEvent::Suspended,
            "invalid heading suspends active exposure");
    Require(referee.Snapshot().Violations == 1 && clock.Calls == 0,
            "rejected position never invents a penalty");
}

// Uses the actual production RaceProgress implementation, not a fake
// clock, so charged fees are verifiably included in lap and sector time.
void TestActualRaceProgressClock()
{
    latebrake::RaceProgress race(2, 1);
    TrackLimitsSteward steward;
    race.Advance(2.0);
    const auto charge = [&](double seconds) {
        return race.AddTimePenalty(seconds);
    };
    auto step = [&](CircuitPoint point) {
        return steward.Update(point, 0.0, 70.0, 0.1, true, charge);
    };
    for (int offense = 0; offense < 3; ++offense)
    {
        if (offense != 0)
        {
            bool rearmed = false;
            for (int i = 0; i < 6; ++i)
                rearmed |= step(kRoad) == TrackLimitsEvent::CleanRejoin;
            Require(rearmed, "real race-clock test re-arms after clean road");
        }
        for (int i = 0; i < 17; ++i) step(kGrass);
    }
    Require(steward.Snapshot().Violations == 3 &&
            steward.Snapshot().Penalties == 1,
            "three independently qualified real-clock excursions");
    Require(race.GetTimePenaltyCount() == 1 &&
            race.GetTotalPenaltySeconds() == 5.0 &&
            race.GetElapsedSeconds() == 7.0,
            "actual race clock charged one exact five-second penalty");
    Require(race.PassCheckpoint(0) &&
            race.GetLastSectorSeconds() == 7.0,
            "real sector includes steward fee exactly once");
    race.Advance(1.0);
    Require(race.PassCheckpoint(1) && race.IsFinished() &&
            race.GetLastLapSeconds() == 8.0,
            "real finished lap retains charged time");
    // A finished race refuses penalties; it cannot be granted a phantom
    // payment, even if a caller mistakenly tries another offroad event.
    Require(!race.AddTimePenalty(5.0) && race.GetTimePenaltyCount() == 1,
            "finished race refuses a second fee");
    race.Reset();
    steward.Reset();
    Require(race.GetTimePenaltyCount() == 0 &&
            steward.Snapshot().Violations == 0,
            "both clock and steward reset for the next attempt");
}

int main()
{
    TestThresholdsAndThreeStrikePenalty();
    TestFailedPenaltyDoesNotInventCredit();
    TestSuspensionInvalidInputAndRejoin();
    TestFrameRatesAndReversedTravel();
    TestWheelProjectionAndTrackLimitsFairness();
    TestActualRaceProgressClock();
    std::cout << "TrackLimitsSteward: warnings, atomic penalty, restarts, "
                 "30/60/120 FPS and input safety PASS (portable only).\n";
    return EXIT_SUCCESS;
}
