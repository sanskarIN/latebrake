#include "Vehicles/SimulationDirectionChange.h"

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
            output.Brake.OpposingThrottle, "opposite travel classified before torque");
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
    ReversalRequiresMeasuredDwell();
}
