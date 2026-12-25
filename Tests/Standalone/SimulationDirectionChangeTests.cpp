#include "Vehicles/SimulationDirectionChange.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace latebrake;

namespace
{
void Verify(bool pass, const char* message)
{
    if (!pass)
    {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

bool Near(double a, double b)
{
    return std::abs(a - b) < 1.e-8;
}

SimulationDirectionSample Sample(double forward, double pedal)
{
    SimulationDirectionSample sample;
    sample.Contact.PhysicsReady = true;
    sample.Contact.DeltaSeconds = .03;
    sample.Contact.Probes.fill({true, 65.0, 1.0});
    sample.ContactEpoch = 17;
    sample.ForwardCmPerSecond = forward;
    sample.PlanarCmPerSecond = std::abs(forward);
    sample.MassKg = 1100;
    sample.EffectiveThrottle = pedal;
    sample.LoadTractionCeiling = 1;
    return sample;
}

void CapsAndContact()
{
    for (double direction : {-1., 1.})
    {
        SimulationDirectionChange policy;
        auto sample = Sample(direction * 6500, -direction);
        auto output = policy.Advance(sample);
        Verify(output.Valid && !output.AllowsPropulsion() &&
            output.Phase == SimulationDirectionPhase::OppositePedalBraking &&
            output.Brake.OpposingThrottle && output.Brake.ForwardForce == 0.,
            "the first opposed contact classifies motion but certifies no elapsed torque");
        for (int i = 0; i < 7; ++i)
            output = policy.Advance(sample);
        Verify(Near(output.Brake.DecelerationCmPerSecondSquared, 750.) &&
            Near(output.Brake.ForwardForce, -direction * 1100. * 750.),
            "forward/backward brake is symmetric and capped");
        sample.Contact.Probes[1] = {};
        sample.Contact.Probes[3] = {};
        output = policy.Advance(sample);
        Verify(Near(output.Brake.DecelerationCmPerSecondSquared, 750. * .45 * .55) &&
            Near(output.Brake.WholeBodyBudgetDeceleration, 750. * .55),
            "one rear contact and whole-body lateral reservation use different scales once");
        sample.Contact.Probes[2] = {};
        sample.Contact.Probes[1] = {true, 65.0, 1.0};
        output = policy.Advance(sample);
        Verify(!output.AllowsPropulsion() && output.Brake.ForwardForce == 0.,
            "front-only contact cannot furnish rear braking or torque");
        sample = Sample(direction * 45., -direction);
        Verify(policy.Advance(sample).Brake.OpposingThrottle, "signed 45 cm/s threshold is inclusive");
    }
}

void TorqueCadenceAndContactIdentity()
{
    auto sample = Sample(6500., -1.);
    SimulationDirectionChange whole;
    SimulationDirectionChange split;
    whole.Advance(sample);
    split.Advance(sample);
    sample.Contact.DeltaSeconds = .10;
    const auto coarse = whole.Advance(sample);
    double meanFine = 0.0;
    sample.Contact.DeltaSeconds = .01;
    for (int i = 0; i < 10; ++i)
        meanFine += split.Advance(sample).Brake.DecelerationCmPerSecondSquared / 10.0;
    Verify(Near(coarse.Brake.DecelerationCmPerSecondSquared, 250.) &&
        Near(coarse.Brake.DecelerationCmPerSecondSquared, meanFine),
        "analytic interval-mean slew is invariant under equal elapsed loaded time");
    sample.Contact.DeltaSeconds = .05;
    const auto full = whole.Advance(sample);
    Verify(Near(full.Brake.DecelerationCmPerSecondSquared, 625.),
        "mature engagement transitions without replacing interval mean by endpoint");

    // Keep one existing rear contact. Lower current physical support and
    // load reduce both actual force and its normalized grip budget now.
    sample.Contact.Probes[1] = {};
    sample.Contact.Probes[3] = {};
    sample.LoadTractionCeiling = .10;
    const auto softRear = whole.Advance(sample);
    Verify(Near(softRear.Brake.DecelerationCmPerSecondSquared, 75.) &&
        Near(softRear.Brake.WholeBodyBudgetDeceleration, 75. / .45),
        "asymmetric rear load is a ceiling, not a latched old pressure or a second scale");

    sample.Contact.Probes[2] = {};
    sample.Contact.Probes[3] = {true, 65.0, 1.0};
    const auto otherRear = whole.Advance(sample);
    Verify(otherRear.Brake.OpposingThrottle && otherRear.Brake.ForwardForce == 0. &&
        !otherRear.AllowsPropulsion(),
        "the other rear corner cannot inherit an interval merely because support count matches");
    const auto newPair = whole.Advance(sample);
    Verify(newPair.Brake.DecelerationCmPerSecondSquared > 0. &&
        newPair.Brake.DecelerationCmPerSecondSquared <= 75.,
        "new consecutive rear support reacquires under the current load ceiling");
}

void CrawlAndPriorityRelease()
{
    for (double direction : {-1., 1.})
    {
        SimulationDirectionChange policy;
        for (int i = 0; i < 6; ++i)
            policy.Advance(Sample(direction * 155., -direction));
        for (double crawl : {145., 130., 100., 70., 50., 46., 45.})
        {
            const auto output = policy.Advance(Sample(direction * crawl, -direction));
            const double expected = (3.0 * crawl) *
                std::sqrt(std::max(0.0, (crawl - 45.0) / 100.0));
            Verify(output.Brake.OpposingThrottle && !output.AllowsPropulsion() &&
                Near(output.Brake.DecelerationCmPerSecondSquared, expected) &&
                Near(output.Brake.ForwardForce, -direction * 1100. * expected),
                "observed setting continuously tapers to zero on either side of the stop window");
        }
        const auto hold = policy.Advance(Sample(direction * 30., -direction));
        Verify(hold.Phase == SimulationDirectionPhase::ConfirmingNearStop &&
            !hold.AllowsPropulsion() && hold.Brake.ForwardForce == 0.,
            "retarding force cannot persist as a residual tail during direction confirmation");
    }

    SimulationDirectionChange priority;
    auto s = Sample(6500., -1.);
    for (int i = 0; i < 7; ++i)
        priority.Advance(s);
    s.BrakeHeld = true;
    const auto service = priority.Advance(s);
    Verify(service.Phase == SimulationDirectionPhase::BrakePriority &&
        service.Brake.ForwardForce == 0.,
        "service or handbrake has first authority and releases any engine-brake state");
    s.BrakeHeld = false;
    Verify(priority.Advance(s).Brake.ForwardForce == 0.,
        "reapplying the same opposite input after brake priority starts a new endpoint");
    s.EffectiveThrottle = 0.;
    Verify(priority.Advance(s).Brake.ForwardForce == 0.,
        "neutral carries no retarding force");
}

void MalformedPressureWitness()
{
    const auto sample = Sample(6500., -1.);
    const auto request = CalculateOpposingThrottleBraking({
        .03, 6500., 6500., 1100., -1., 1., 1., 1., false, false}, 45.);
    SimulationEngineBrakeSample witness{sample.Contact, sample.ContactEpoch,
        sample.ForwardCmPerSecond, sample.MassKg, request, false};
    SimulationEngineBrakeBlend provider;
    provider.Advance(witness);
    Verify(provider.Advance(witness).Delivered.DecelerationCmPerSecondSquared > 0.,
        "coherent source witness releases some true opposite-pedal brake");
    witness.Requested.WholeBodyBudgetDeceleration = 40.;
    const auto badBudget = provider.Advance(witness);
    Verify(!badBudget.EvidenceValid && badBudget.Delivered.OpposingThrottle &&
        badBudget.Delivered.ForwardForce == 0.,
        "inconsistent braking/lateral composition cannot inject force or grant motor");
    witness.Requested = request;
    Verify(provider.Advance(witness).Delivered.ForwardForce == 0.,
        "valid source after a malformed receipt cannot inherit pressure");
    ++witness.ContactEpoch;
    Verify(provider.Advance(witness).Delivered.ForwardForce == 0.,
        "teleport rotates the actual brake episode even at identical signed motion");
}

void ReversalRequiresMeasuredDwell()
{
    SimulationDirectionChange policy;
    for (double speed : {300., 200., 100., 70.})
        Verify(policy.Advance(Sample(speed, -1.)).Brake.OpposingThrottle,
            "continuously opposed approaching stop remains braking");
    for (double age : {0., .03, .06, .09})
    {
        const auto output = policy.Advance(Sample(30., -1.));
        Verify(output.Phase == SimulationDirectionPhase::ConfirmingNearStop &&
            !output.AllowsPropulsion() && Near(output.EndNearStopSeconds, age),
            "only paired near-stop endpoints earn dwell, never torque on the qualifying interval");
    }
    Verify(policy.Advance(Sample(30., -1.)).AllowsPropulsion(), "later measured endpoint admits reverse");
    auto moved = Sample(30., -1.);
    ++moved.ContactEpoch;
    const auto reset = policy.Advance(moved);
    Verify(!reset.AllowsPropulsion() && reset.EndNearStopSeconds == 0.,
        "teleport resets prior direction proof even at the same sampled speed");
    moved.ForwardCmPerSecond = -20.;
    moved.PlanarCmPerSecond = 20.;
    moved.BrakeHeld = true;
    Verify(policy.Advance(moved).Phase == SimulationDirectionPhase::BrakePriority,
        "actual brake selection wins before directional control");
    moved = Sample(0., -1.);
    moved.PlanarCmPerSecond = 2000.;
    Verify(policy.Advance(moved).AllowsPropulsion(),
        "pure sideways travel does not masquerade as opposite drive-axis motion");
    moved.ForwardCmPerSecond = std::numeric_limits<double>::quiet_NaN();
    Verify(!policy.Advance(moved).Valid, "invalid motion invalidates existing state");
}
}

int main()
{
    CapsAndContact();
    TorqueCadenceAndContactIdentity();
    CrawlAndPriorityRelease();
    MalformedPressureWitness();
    ReversalRequiresMeasuredDwell();
}
