#include "Vehicles/SimulationDirectionChange.h"
#include "Vehicles/SimulationSpeedAuthority.h"

#include <cmath>
#include <cstdlib>
#include <iostream>

using namespace latebrake;

namespace
{
void Require(bool condition, const char* problem)
{
    if (!condition)
    {
        std::cerr << problem << '\n';
        std::exit(EXIT_FAILURE);
    }
}

SimulationSpeedSample Road(double vx = 6500.)
{
    SimulationSpeedSample frame;
    frame.Contact.PhysicsReady = true;
    frame.Contact.DeltaSeconds = .03;
    frame.Contact.Probes.fill({true, 65., 1.});
    frame.ContactEpoch = 6;
    frame.VelocityX = vx;
    frame.ForwardX = 1.;
    frame.MassKg = 1100.;
    frame.ForwardCapCmPerSecond = 6000.;
    return frame;
}

void RampAndCoherentContact()
{
    SimulationSpeedAuthority authority;
    auto s = Road();
    const auto first = authority.Advance(s);
    Require(first.Valid && first.AppliedDeceleration == 0. &&
        first.ResidualGripLimitedDeceleration > 0., "first endpoint establishes only a baseline");
    for (double expected : {.125, .375, .625, .875, 1.})
    {
        const auto next = authority.Advance(s);
        Require(next.Valid && next.ForceX < 0. && next.ForceY == 0. &&
            std::abs(next.AppliedDeceleration / next.ResidualGripLimitedDeceleration - expected) < 1.e-8,
            "same four contacts produce precisely integrated monotone authority");
    }
    s.Contact.Probes[0] = {};
    Require(authority.Advance(s).AppliedDeceleration == 0.,
        "losing a support identity discards inherited governor authority");
    Require(authority.Advance(s).AppliedDeceleration > 0., "qualified three-contact ramp starts fresh");
    s.Contact.Probes[1] = {};
    s.Contact.Probes[2] = {};
    const auto one = authority.Advance(s);
    Require(one.Valid && one.Phase == SimulationSpeedPhase::UnsupportedOverspeed && one.ForceX == 0.,
        "single physical probe cannot request extra longitudinal force");
    s = Road();
    Require(authority.Advance(s).ForceX == 0., "restored contact still needs two endpoints");
    Require(authority.Advance(s).ForceX < 0., "prior fresh contact can be integrated");
    ++s.ContactEpoch;
    Require(authority.Advance(s).ForceX == 0., "teleport invalidates old continuity");
}

void RealDirectionAndBrakePriority()
{
    SimulationSpeedAuthority authority;
    auto frame = Road(-1800.);
    authority.Advance(frame);
    const auto backward = authority.Advance(frame);
    Require(backward.ForceX > 0. && backward.DirectionalCapCmPerSecond == 1000.,
        "reverse damping opposes signed body-axis travel");
    frame.OtherLongitudinalBrake = true;
    const auto service = authority.Advance(frame);
    Require(service.Phase == SimulationSpeedPhase::BrakePriority && service.ForceX == 0.,
        "service request wins instead of stacking a governor force");
    frame.OtherLongitudinalBrake = false;
    Require(authority.Advance(frame).ForceX == 0., "brake release starts a new endpoint pair");
    auto forward = Road();
    SimulationDirectionChange pedal;
    const SimulationDirectionSample demand{forward.Contact, forward.ContactEpoch,
        6500., 6500., forward.MassKg, -1., 1., 1., 1., false};
    const auto baseline = pedal.Advance(demand);
    Require(baseline.Valid && baseline.Brake.OpposingThrottle &&
        !baseline.AllowsPropulsion() && baseline.Brake.ForwardForce == 0.,
        "first opposing endpoint interlocks propulsion without inventing elapsed braking");
    forward.OtherLongitudinalBrake = baseline.Brake.OpposingThrottle;
    const auto firstPriority = authority.Advance(forward);
    Require(firstPriority.Phase == SimulationSpeedPhase::BrakePriority &&
        firstPriority.ForceX == 0., "first opposing endpoint holds governor priority");
    const auto opposing = pedal.Advance(demand);
    Require(opposing.Valid && opposing.Brake.OpposingThrottle &&
        !opposing.AllowsPropulsion() && opposing.Brake.ForwardForce < 0.,
        "second coherent opposing endpoint delivers real retarding force");
    forward.OtherLongitudinalBrake = opposing.Brake.OpposingThrottle;
    const auto prioritized = authority.Advance(forward);
    Require(prioritized.Phase == SimulationSpeedPhase::BrakePriority &&
        prioritized.ForceX == 0., "opposite-pedal brake has priority over the speed governor");
    auto sliding = Road(3500.);
    sliding.VelocityY = 6000.;
    const auto slip = authority.Advance(sliding);
    Require(slip.Valid && slip.Phase == SimulationSpeedPhase::WithinLimit && slip.ForceY == 0.,
        "high lateral speed alone cannot produce a longitudinal limiter force");
}
}

int main()
{
    RampAndCoherentContact();
    RealDirectionAndBrakePriority();
}
