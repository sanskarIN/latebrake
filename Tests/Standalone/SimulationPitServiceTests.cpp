#include "Vehicles/SimulationPitService.h"

#include <cmath>
#include <cstdlib>
#include <iostream>

using namespace latebrake;

namespace
{
void Require(bool ok, const char* message)
{
    if (!ok)
    {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

struct Visit
{
    static constexpr double Step = 1./60.;
    SimulationPitService admission;
    RacePitService timer;
    ChassisGroundContactSample contact;
    PitServiceObservation sample{Step, RacePitBay.X, RacePitBay.Y, 0., 0.,
        true, false, true, true, true, true};
    std::uint64_t epoch = 4;
    SimulationPitAdmission last;

    Visit()
    {
        contact.DeltaSeconds = Step;
        contact.PhysicsReady = true;
        contact.Probes.fill({true, 65., 1.});
    }

    bool Frame()
    {
        last = admission.Advance(sample, contact, epoch, timer.IsArmed());
        auto actual = sample;
        actual.StableGround = last.Valid && last.ParkedInterval;
        actual.OutsideRearmAllowed = last.Valid && last.RearmAllowed;
        actual.InsideVisitAllowed = last.Valid && last.VisitAllowed;
        if (!timer.Observe(actual)) return false;
        admission.ServiceCommitted();
        return true;
    }
};

void EarnOriginalHoldWithoutStaleDwell(Visit& visit)
{
    Require(!visit.Frame() && !visit.last.ParkedInterval &&
        visit.timer.ProgressFraction() == 0., "the initial resting endpoint grants no time");
    for (int i = 1; i < 150; ++i)
    {
        Require(!visit.Frame() && visit.last.ParkedInterval &&
            std::abs(visit.timer.ProgressFraction() - i/150.) < 1.e-8,
            "the untouched service timer earns exactly one measured interval");
    }
    Require(visit.Frame() && visit.timer.StopCount() == 1 && !visit.timer.IsArmed(),
        "exact original 2.5s continuous supported hold services once");
    Require(!visit.Frame() && visit.timer.StopCount() == 1,
        "continuing to park cannot award duplicate service");
}

void GenuineDepartureRearmsOnce()
{
    Visit visit;
    EarnOriginalHoldWithoutStaleDwell(visit);
    visit.sample.X = 260.;
    visit.sample.PlanarSpeedCmPerSecond = 300.;
    Require(!visit.Frame() && !visit.timer.IsArmed(), "painted bay lip is not an independent exit");
    visit.sample.X = 320.;
    visit.sample.PlanarSpeedCmPerSecond = 0.;
    Require(!visit.Frame() && !visit.timer.IsArmed(), "teleporting and idling outside earns no rearm");
    visit.sample.PlanarSpeedCmPerSecond = 300.;
    ++visit.epoch;
    Require(!visit.Frame() && !visit.last.RearmAllowed, "fresh exit endpoint earns no time");
    for (int i = 1; i < 11; ++i)
    {
        visit.sample.X += 5.;
        Require(!visit.Frame() && !visit.last.RearmAllowed &&
            std::abs(visit.last.ExitDisplacementCm - i*5.) < 1.e-8 &&
            std::abs(visit.last.SupportedExitSeconds - i*Visit::Step) < 1.e-8,
            "only coherent supported trajectory advances exit proof");
    }
    visit.contact.Probes[1] = {};
    visit.sample.X += 5.;
    Require(!visit.Frame() && !visit.timer.IsArmed() && !visit.last.RearmAllowed,
        "one lost probe before admission erases the accumulated departure");
    visit.contact.Probes[1] = {true, 65., 1.};
    for (int i = 0; i <= 11; ++i)
    {
        visit.sample.X += 5.;
        Require(!visit.Frame() && visit.last.RearmAllowed == (i == 11) &&
            visit.timer.IsArmed() == (i == 11),
            "post-gap exit must rebuild all dwell and net displacement");
    }
    Require(visit.timer.StopCount() == 1, "physical rearm alone never commits maintenance");
}

void PresetSwapCannotRearmSimulation()
{
    Visit visit;
    EarnOriginalHoldWithoutStaleDwell(visit);
    auto arcade = visit.sample;
    arcade.X = 260.;
    Require(!visit.timer.Observe(arcade) && visit.timer.IsArmed(),
        "legacy Arcade uses its original immediate geometric rearm");
    visit.admission.Suspend();
    Require(!visit.Frame() && !visit.last.VisitAllowed && visit.timer.ProgressFraction() == 0.,
        "local Simulation still requires a physically measured exit after mode change");
    visit.admission.Reset();
    visit.timer.Reset();
    Require(!visit.Frame() && visit.last.VisitAllowed && visit.timer.StopCount() == 0,
        "new-race reset clears the independent visit requirement");
}

void CrawlAndRelocationDropProgress()
{
    Visit visit;
    visit.sample.PlanarSpeedCmPerSecond = 30.;
    visit.Frame();
    for (int i = 0; i < 44; ++i)
    {
        visit.sample.X += .5;
        Require(!visit.Frame() && visit.last.ParkedInterval, "small measured movement is bounded");
    }
    visit.sample.X += .5;
    Require(!visit.Frame() && !visit.last.ParkedInterval && visit.timer.ProgressFraction() == 0.,
        "slow crawl beyond 22cm cannot complete a parked hold");
    visit.Frame();
    Require(visit.timer.ProgressFraction() > 0., "fresh supported interval can begin another hold");
    ++visit.epoch;
    Require(!visit.Frame() && !visit.last.ParkedInterval && visit.timer.ProgressFraction() == 0.,
        "same measured coordinate after teleport revision cannot inherit dwell");
}
}

int main()
{
    GenuineDepartureRearmsOnce();
    CrawlAndRelocationDropProgress();
    PresetSwapCannotRearmSimulation();
}
