#include "Vehicles/SimulationPowerReapplication.h"
#include "Vehicles/SimulationDriveDelivery.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;

void Check(bool ok, const char* message)
{
    if (!ok)
    {
        std::cerr << "SimulationPowerReapplication FAIL: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

bool Near(double left, double right)
{
    return std::abs(left - right) <= 1.0e-8 * std::max({1.0, std::abs(left), std::abs(right)});
}

SimulationPowerReapplicationSample Rolling(double available, double requested, double dt,
    double sign = 1.0, unsigned mask = 15u)
{
    SimulationPowerReapplicationSample s;
    s.Contact.PhysicsReady = true;
    s.Contact.DeltaSeconds = dt;
    for (unsigned i = 0; i < s.Contact.Probes.size(); ++i)
        s.Contact.Probes[i] = {(mask & (1u << i)) != 0u, 55.0, 0.95};
    s.ContactEpoch = 22;
    s.ForwardCmPerSecond = sign > 0.0 ? 2400.0 : -850.0;
    s.MassKg = 1000.0;
    s.SelectedGear = sign > 0.0 ? 3 : -1;
    s.RequestedForwardForce = sign * s.MassKg * requested;
    const auto ground = EvaluateChassisGroundContact(s.Contact);
    const auto rear = EvaluateDrivenChassisContact(s.Contact);
    // Construct an observed rear-budget constraint rather than requesting
    // impossible lateral force merely to produce a desired scalar result.
    const double grip = std::clamp(available /
        (SimulationCombinedGripBudget * std::max(rear.Limit, .01)), .35, 4.0);
    const double rearCeiling = std::min(rear.Limit,
        available / (SimulationCombinedGripBudget * grip));
    s.CurrentCap = CalculateTractionLimitedPropulsion({dt, s.MassKg, s.RequestedForwardForce,
        0., grip, ground.ContactTractionScale, rearCeiling, false});
    return s;
}

double ActualAcceleration(const SimulationPowerReapplicationSample& s,
    const SimulationPowerReapplicationFrame& out)
{
    Check(out.Cap.Valid && out.Cap.ForceScale <= s.CurrentCap.ForceScale &&
        Near(out.Cap.ForwardForce, s.RequestedForwardForce * out.Cap.ForceScale),
        "one common signed receipt never exceeds the current admitted physical allowance");
    return std::abs(out.Cap.ForwardForce) / s.MassKg;
}

void RecoveredCapacityOnlyAndImmediateLoss()
{
    for (double sign : {-1., 1.})
    {
        SimulationPowerReapplication model;
        auto low = Rolling(400., 1200., .03, sign);
        const auto tight = model.Advance(low);
        Check(tight.Phase == SimulationPowerReapplicationPhase::Baseline &&
            Near(ActualAcceleration(low, tight), 400.),
            "existing cap still owns the first grip-limited rolling endpoint");
        auto high = Rolling(1000., 1200., .10, sign);
        const auto ramp = model.Advance(high);
        Check(ramp.Phase == SimulationPowerReapplicationPhase::Recovering &&
            Near(ActualAcceleration(high, ramp), 525.) &&
            Near(ramp.EndAvailableAcceleration, 650.) &&
            Near(high.CurrentCap.AvailableForwardForce, ramp.Cap.AvailableForwardForce),
            "only recovery receives an analytic allowance ramp; raw physical ceiling remains observable");
        Check(ramp.Cap.ForwardForce * sign > 0.0, "both rolling directions preserve the existing sign");

        low = Rolling(300., 1200., .03, sign);
        const auto loss = model.Advance(low);
        Check(Near(ActualAcceleration(low, loss), 300.) && Near(loss.EndAvailableAcceleration, 300.),
            "new stricter grip applies for the full frame without stale stored torque");
    }
}

void ReleasedLateralUseFreesPowerGradually()
{
    SimulationPowerReapplication model;
    auto current = Rolling(1000., 1400., .10);
    // Both side loads fit the existing 1050 cm/s^2 lateral envelope at
    // unit grip. Rear support, throttle, gear and pose stay constant.
    current.CurrentCap = CalculateTractionLimitedPropulsion({
        .10, current.MassKg, current.RequestedForwardForce,
        -1000.0 * current.MassKg, 1.0, 1.0, 1.0, false});
    const auto inCorner = model.Advance(current);
    const double previous = ActualAcceleration(current, inCorner);
    current.CurrentCap = CalculateTractionLimitedPropulsion({
        .10, current.MassKg, current.RequestedForwardForce,
        -300.0 * current.MassKg, 1.0, 1.0, 1.0, false});
    const auto unwinding = model.Advance(current);
    Check(unwinding.Phase == SimulationPowerReapplicationPhase::Recovering &&
        Near(ActualAcceleration(current, unwinding), previous + 125.0) &&
        unwinding.EndAvailableAcceleration < current.CurrentCap.AvailableForwardForce / current.MassKg,
        "a measured fall in lateral occupation frees bounded power without changing rear contact");
}

void ExactRequestIntersectionAndPartition()
{
    SimulationPowerReapplication one;
    SimulationPowerReapplication divided;
    const auto baseline = Rolling(200., 1300., .03);
    one.Advance(baseline);
    divided.Advance(baseline);
    const auto raised = Rolling(1000., 300., .10);
    const auto whole = one.Advance(raised);
    Check(whole.Cap.Valid && !whole.Cap.GripLimited &&
        Near(ActualAcceleration(raised, whole), 280.) &&
        Near(whole.EndAvailableAcceleration, 450.),
        "integrate min(request, capacity(t)), not min(request, mean capacity); no derived grip flag");

    const auto shortFrame = Rolling(1000., 300., .02);
    double sum = 0.0;
    SimulationPowerReapplicationFrame last;
    for (int i = 0; i < 5; ++i)
    {
        last = divided.Advance(shortFrame);
        sum += ActualAcceleration(shortFrame, last);
    }
    Check(Near(whole.EndAvailableAcceleration, last.EndAvailableAcceleration) &&
        Near(ActualAcceleration(raised, whole), sum / 5.0),
        "equal measured rear and clock history is invariant under interval partition");
}

void DoNotCreateIndependentThrottleOrLandingPolicy()
{
    SimulationPowerReapplication model;
    auto sample = Rolling(400., 100., .03);
    model.Advance(sample);
    sample = Rolling(1000., 800., .03);
    Check(Near(ActualAcceleration(sample, model.Advance(sample)), 800.),
        "unused capacity under modest pedal cannot cause a later independent throttle lag");

    model.Advance(Rolling(400., 1200., .03));
    auto touchdown = Rolling(1000., 900., .10);
    touchdown.Contact.ChassisVerticalSpeedCmPerSecond = 170.;
    const auto landing = model.Advance(touchdown);
    Check(landing.Phase == SimulationPowerReapplicationPhase::Bypassed &&
        Near(ActualAcceleration(touchdown, landing), 900.),
        "changing vertical contact remains owned by the existing landing/drive policies");
    auto standstill = Rolling(1000., 900., .10);
    standstill.ForwardCmPerSecond = 0.;
    Check(model.Advance(standstill).Phase == SimulationPowerReapplicationPhase::Bypassed,
        "recorded power recovery cannot make a second launch policy");

    model.Advance(Rolling(300., 1200., .04));
    auto shifting = Rolling(900., 800., .04);
    shifting.Shifting = true;
    Check(model.Advance(shifting).Phase == SimulationPowerReapplicationPhase::Bypassed,
        "shift torque availability remains with the original transmission/clutch");
    const auto neutral = Rolling(900., 0., .04);
    Check(model.Advance(neutral).Phase == SimulationPowerReapplicationPhase::Bypassed,
        "zero request owns its release, never a retained motor command");
}

void ContactIdentityAndInvalidReceipts()
{
    SimulationPowerReapplication model;
    model.Advance(Rolling(250., 1000., .03, 1., 7));
    auto otherRear = Rolling(500., 800., .10, 1., 11);
    const auto swapped = model.Advance(otherRear);
    Check(swapped.Phase == SimulationPowerReapplicationPhase::Baseline &&
        Near(ActualAcceleration(otherRear, swapped), 500.),
        "equal-count rear contact swap cannot inherit an earlier capacity episode");

    model.Advance(Rolling(250., 1000., .03));
    auto relocated = Rolling(900., 800., .10);
    ++relocated.ContactEpoch;
    const auto relocatedFrame = model.Advance(relocated);
    Check(relocatedFrame.Phase == SimulationPowerReapplicationPhase::Baseline &&
        Near(ActualAcceleration(relocated, relocatedFrame), 800.),
        "new placement and same apparent speed still require a new witness");

    model.Advance(Rolling(250., 1000., .03));
    auto rebound = Rolling(900., 800., .10);
    rebound.ForwardCmPerSecond = 4000.;
    Check(model.Advance(rebound).Phase == SimulationPowerReapplicationPhase::Baseline,
        "a discontinuous chassis speed observation is not continuous capacity recovery");

    auto malformed = Rolling(900., 800., .10);
    malformed.CurrentCap.ForceScale = std::numeric_limits<double>::quiet_NaN();
    const auto invalid = model.Advance(malformed);
    Check(!invalid.Cap.Valid && invalid.Cap.ForwardForce == 0.,
        "malformed capacity receipt cannot authorize motor torque");
    model.Suspend();
    rebound = Rolling(900., 800., .10);
    Check(Near(ActualAcceleration(rebound, model.Advance(rebound)), 800.),
        "reset does not carry a restriction into a fresh ordinary rolling episode");
}
} // namespace

int main()
{
    RecoveredCapacityOnlyAndImmediateLoss();
    ReleasedLateralUseFreesPowerGradually();
    ExactRequestIntersectionAndPartition();
    DoNotCreateIndependentThrottleOrLandingPolicy();
    ContactIdentityAndInvalidReceipts();
    std::cout << "SimulationPowerReapplication: all checks passed\n";
    return EXIT_SUCCESS;
}
