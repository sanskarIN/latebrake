#include "Vehicles/SimulationDriveDelivery.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;

void Check(bool value, const char* requirement)
{
    if (!value)
    {
        std::cerr << "SimulationDriveDelivery FAIL: " << requirement << '\n';
        std::exit(EXIT_FAILURE);
    }
}

SimulationDriveSample Frame(double dt, double speed, double demand, int gear = 1,
    unsigned probes = 15u, bool shifting = false, bool braking = false)
{
    SimulationDriveSample sample{};
    sample.Contact.DeltaSeconds = dt;
    sample.Contact.PhysicsReady = true;
    for (unsigned i = 0; i < sample.Contact.Probes.size(); ++i)
        sample.Contact.Probes[i] = {(probes & (1u << i)) != 0u, 45.0, 0.96};
    sample.SelectedGear = {true, gear, 2650, .94, shifting};
    sample.ForwardCmPerSecond = speed;
    sample.EffectiveThrottle = demand;
    sample.Braking = braking;
    return sample;
}

bool Unit(double x)
{
    return std::isfinite(x) && x >= 0.0 && x <= 1.0;
}

void CheckBounded(const SimulationDriveOutput& output)
{
    Check(output.Valid && output.DrivenProbes >= 0 && output.DrivenProbes <= 2 &&
        Unit(output.EndCoupling) && Unit(output.MeanCoupling) &&
        Unit(output.CurveFraction) && Unit(output.DeliveryFactor) &&
        Unit(output.RearTractionLimit) && std::isfinite(output.ModeledEngineRpm),
        "every accepted sample has finite modeled RPM and bounded unit outputs");
    Check(output.DeliveryFactor <= output.MeanCoupling + 1.0e-12,
        "engine curve does not amplify modeled contact coupling");
}

void ContactOnlyConstrainsDrive()
{
    SimulationDriveDelivery delivery;
    const auto frontOnly = delivery.Advance(Frame(.04, 200.0, .8, 1, 3u));
    CheckBounded(frontOnly);
    Check(frontOnly.DrivenProbes == 0 && frontOnly.RearTractionLimit == 0.0 &&
        frontOnly.DeliveryFactor == 0.0, "front contacts cannot supply rear-wheel drive authority");
    const auto oneRear = delivery.Advance(Frame(.04, 200.0, .8, 1, 5u));
    CheckBounded(oneRear);
    const auto bothRear = delivery.Advance(Frame(.04, 200.0, .8, 1, 12u));
    CheckBounded(bothRear);
    Check(oneRear.DrivenProbes == 1 && bothRear.DrivenProbes == 2 &&
        oneRear.RearTractionLimit > 0.0 && oneRear.RearTractionLimit < bothRear.RearTractionLimit &&
        bothRear.RearTractionLimit <= .45, "single driven probe may not restore an axle's authority");
    const auto invalid = Frame(.04, 200.0, .8, 1, 15u);
    auto malformed = invalid;
    malformed.Contact.Probes[2].GroundNormalZ = std::numeric_limits<double>::quiet_NaN();
    Check(!delivery.Advance(malformed).Valid && !delivery.Readout().Valid,
        "corrupt live contact clears last propulsion rather than reusing stale output");
}

void TimedLaunchAndDirection()
{
    SimulationDriveDelivery whole;
    SimulationDriveDelivery partitioned;
    const auto single = whole.Advance(Frame(.10, 100.0, .75));
    CheckBounded(single);
    double totalMean = 0.0;
    double previousEnd = 0.0;
    for (int i = 0; i < 5; ++i)
    {
        const auto next = partitioned.Advance(Frame(.02, 100.0, .75));
        CheckBounded(next);
        Check(next.Phase == SimulationDrivePhase::LaunchCoupling &&
            next.EndCoupling > previousEnd, "fixed launch demand couples progressively");
        previousEnd = next.EndCoupling;
        totalMean += next.MeanCoupling / 5;
    }
    Check(std::abs(single.EndCoupling - previousEnd) < 1.0e-9 &&
        std::abs(single.MeanCoupling - totalMean) < 1.0e-9,
        "first-order coupling is determined by elapsed time, not frame count");
    const auto opposing = partitioned.Advance(Frame(.04, 1400.0, -.7, -1));
    Check(opposing.Phase == SimulationDrivePhase::DirectionInterlock &&
        opposing.DeliveryFactor == 0.0, "wrong-direction torque is forbidden while moving forward");
    const auto reverse = partitioned.Advance(Frame(.04, -1400.0, -.7, -1));
    Check(reverse.Gear == -1 && reverse.DeliveryFactor > 0.0,
        "correctly selected reverse can deliver torque while rolling backward");
}

void SelectedGearAndReleasedInputs()
{
    SimulationDriveDelivery delivery;
    for (int i = 0; i < 20; ++i)
        CheckBounded(delivery.Advance(Frame(.04, 2300.0, 1.0)));
    const auto captured = delivery.Readout();
    const auto shift = delivery.Advance(Frame(.04, 2300.0, 1.0, 2, 15u, true));
    Check(shift.Gear == 2 && shift.Phase == SimulationDrivePhase::ShiftOpen &&
        shift.EndCoupling == 0.0 && shift.DeliveryFactor == 0.0,
        "upstream selector shift opens delivery without selecting another gear");
    const auto reclose = delivery.Advance(Frame(.04, 2300.0, 1.0, 2));
    Check(reclose.Phase == SimulationDrivePhase::ShiftRecoupling &&
        reclose.EndCoupling > 0.0 && reclose.EndCoupling < captured.EndCoupling,
        "recoupling cannot inherit the old gear's closed clutch");
    const auto missedShiftFlag = delivery.Advance(Frame(.04, 2700.0, .8, 3));
    Check(missedShiftFlag.Gear == 3 &&
        missedShiftFlag.Phase == SimulationDrivePhase::ShiftRecoupling,
        "different authoritative gear opens the prior coupling even without shift flag");
    const auto stopped = delivery.Advance(Frame(.04, 1700.0, 1.0, 3, 15u, false, true));
    Check(stopped.Phase == SimulationDrivePhase::Braking && stopped.DeliveryFactor == 0.0 &&
        stopped.EndCoupling == 0.0, "service brake overrides modeled torque");
    const auto coast = delivery.Advance(Frame(.04, 1700.0, 0.0, 3));
    Check(coast.DeliveryFactor == 0.0 && coast.Phase == SimulationDrivePhase::Uncoupled,
        "coasting cannot add motor thrust");
    delivery.Suspend();
    Check(!delivery.Readout().Valid && delivery.Readout().DeliveryFactor == 0.0,
        "suspend clears stale output");
    auto invalidGear = Frame(.04, 200.0, 1.0, 5);
    Check(!delivery.Advance(invalidGear).Valid, "unknown gear must fail closed");
}
void StraddledSelectorAndDriveClock()
{
    AutomaticTransmission oneBox;
    AutomaticTransmission splitBox;
    SimulationDriveDelivery one;
    SimulationDriveDelivery split;
    const auto withActualSelector = [](AutomaticTransmission& box,
        SimulationDriveDelivery& model, double dt)
    {
        auto sample = Frame(dt, 1600.0, .9);
        sample.SelectedGear = box.Advance({dt, 1600.0, .9, 6500.0, false, true});
        return model.Advance(sample);
    };

    for (double dt : {.03, .10, .04})
    {
        const auto a = withActualSelector(oneBox, one, dt);
        const auto b = withActualSelector(splitBox, split, dt);
        Check(a.Phase == SimulationDrivePhase::ShiftOpen &&
            b.Phase == SimulationDrivePhase::ShiftOpen &&
            a.DeliveryFactor == 0.0 && b.DeliveryFactor == 0.0,
            "seed both models from the actual authoritative open-shift sequence");
    }
    const auto whole = withActualSelector(oneBox, one, .10);
    const auto splitOpen = withActualSelector(splitBox, split, .04);
    const auto splitClosed = withActualSelector(splitBox, split, .06);
    Check(whole.Phase == SimulationDrivePhase::ShiftRecoupling &&
        splitOpen.DeliveryFactor == 0.0 &&
        splitClosed.Phase == SimulationDrivePhase::ShiftRecoupling,
        "shift boundary opens no torque even if selector bool ends precisely there");
    Check(std::abs(whole.CoupledIntervalSeconds - .06) < 1.e-9 &&
        std::abs(splitClosed.CoupledIntervalSeconds - .06) < 1.e-9 &&
        std::abs(whole.EndCoupling - splitClosed.EndCoupling) < 1.e-9 &&
        std::abs(whole.ModeledEngineRpm - splitClosed.ModeledEngineRpm) < 1.e-8 &&
        std::abs(.10 * whole.DeliveryFactor - .06 * splitClosed.DeliveryFactor) < 1.e-9 &&
        std::abs(.10 * whole.MeanCoupling - .06 * splitClosed.MeanCoupling) < 1.e-9,
        "mixed tick and split witness agree in endpoint, virtual rpm and integrated torque budget");
    CheckBounded(whole);
}

void ShiftReceiptPriorityAndMissingWitness()
{
    auto open = Frame(.06, 1600.0, .8, 2, 15u, true);
    open.SelectedGear.HasShiftInterval = true;
    open.SelectedGear.ShiftOpenSeconds = .06;
    auto tail = Frame(.10, 1600.0, .8, 2);
    tail.SelectedGear.HasShiftInterval = true;
    tail.SelectedGear.ShiftOpenSeconds = .04;

    SimulationDriveDelivery model;
    const auto noWitness = model.Advance(tail);
    Check(noWitness.Valid && noWitness.DeliveryFactor == 0.0 &&
        noWitness.CoupledIntervalSeconds == 0.0,
        "an isolated selector tail cannot retroactively attest previous clutch/contact state");

    model.Suspend();
    model.Advance(open);
    auto newContact = tail;
    newContact.Contact.Probes[2] = {};
    const auto changed = model.Advance(newContact);
    Check(changed.Valid && changed.DeliveryFactor == 0.0 &&
        changed.CoupledIntervalSeconds == 0.0,
        "changed driven contact cannot inherit an earlier loaded open episode");

    model.Suspend();
    model.Advance(open);
    auto priority = tail;
    priority.Braking = true;
    auto result = model.Advance(priority);
    Check(result.Phase == SimulationDrivePhase::Braking && result.DeliveryFactor == 0.0,
        "service brake wins even when selector reports a valid closed tail");

    model.Suspend();
    model.Advance(open);
    priority = tail;
    priority.EffectiveThrottle = 0.0;
    result = model.Advance(priority);
    Check(result.Phase == SimulationDrivePhase::Uncoupled && result.DeliveryFactor == 0.0,
        "released throttle does not inherit power from a timed selector transition");

    model.Suspend();
    model.Advance(open);
    priority = tail;
    priority.EffectiveThrottle = -.8;
    result = model.Advance(priority);
    Check(result.Phase == SimulationDrivePhase::DirectionInterlock && result.DeliveryFactor == 0.0,
        "opposed direction owns zero drive ahead of any certified tail");

    model.Suspend();
    auto oldNeutral = open;
    oldNeutral.EffectiveThrottle = 0.0;
    model.Advance(oldNeutral);
    result = model.Advance(tail);
    Check(result.Valid && result.DeliveryFactor == 0.0 &&
        result.CoupledIntervalSeconds == 0.0,
        "a late throttle after a coasting shift cannot retroactively qualify powered tail time");

    auto invalid = tail;
    invalid.SelectedGear.ShiftOpenSeconds = .11;
    Check(!model.Advance(invalid).Valid, "cut longer than actual tick closes invalid authority");
    invalid = open;
    invalid.SelectedGear.ShiftOpenSeconds = .02;
    Check(!model.Advance(invalid).Valid,
        "selector still in shift cannot also grant a partial timed drive interval");
    invalid = tail;
    invalid.SelectedGear.ShiftOpenSeconds = std::numeric_limits<double>::quiet_NaN();
    Check(!model.Advance(invalid).Valid && !model.Readout().Valid,
        "nonfinite selector timing clears the live report");
}
} // namespace

int main()
{
    ContactOnlyConstrainsDrive();
    TimedLaunchAndDirection();
    SelectedGearAndReleasedInputs();
    StraddledSelectorAndDriveClock();
    ShiftReceiptPriorityAndMissingWitness();
    std::cout << "Simulation drivetrain: measured support, launch, gear, and invalid inputs passed.\n";
    return EXIT_SUCCESS;
}
