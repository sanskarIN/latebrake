#include "Vehicles/SimulationSteeringAuthority.h"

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
        std::cerr << "SimulationSteeringAuthority FAIL: " << requirement << '\n';
        std::exit(EXIT_FAILURE);
    }
}

bool Close(double a, double b, double tolerance = 1.0e-9)
{
    return std::abs(a-b) <= tolerance;
}

SimulationSteeringFrame Sample(double time, unsigned mask = 15u, std::uint64_t epoch = 108u)
{
    SimulationSteeringFrame s{};
    s.Ground.DeltaSeconds = time;
    s.Ground.PhysicsReady = true;
    s.ContactEpoch = epoch;
    for (unsigned i = 0; i < s.Ground.Probes.size(); ++i)
        s.Ground.Probes[i] = {(mask & (1u << i)) != 0u, 51.0, .94};
    return s;
}

void Brake(SimulationSteeringFrame& s, int probes, double maximum, double actual)
{
    s.ServiceBrakeRequested = true;
    s.HasFrontBrakeProposal = true;
    s.BrakePlanFrontProbes = probes;
    s.FrontBrakeCapacityForce = maximum;
    s.FrontBrakeAppliedForce = actual;
}

void CoverageAndMotionEstimate()
{
    SimulationSteeringAuthority controller;
    const auto rear = controller.Advance(Sample(.05, 12u));
    Check(rear.Valid && rear.FrontProbes == 0 && rear.MeanAuthority == 0.0 &&
        rear.Phase == SimulationSteeringPhase::NoFrontSupport,
        "two rear probes cannot supply the front axle's yaw authority");
    const auto single = controller.Advance(Sample(.05, 1u));
    Check(single.Valid && single.FrontProbes == 1 && single.AvailableAuthority == 0.0,
        "a single real front support is not enough without whole-chassis support");
    const auto mixed = controller.Advance(Sample(.05, 5u));
    Check(mixed.Valid && mixed.FrontProbes == 1 && mixed.AvailableAuthority > 0.0 &&
        mixed.AvailableAuthority < 1.0,
        "one front and one rear probe grant only conservative local steering authority");

    auto front = Sample(.05, 3u);
    front.HasLoadEstimate = true;
    front.FrontLoadFraction = .30;
    front.FrontSurfaceGrip = .80;
    front.FrontThermalGrip = .75;
    const auto limited = controller.Advance(front);
    Check(limited.Valid && limited.FrontProbes == 2 && Close(limited.ContactAndGripFraction, .36),
        "qualified estimated load and two separate front grip terms bound the existing yaw request");
    Check(limited.AvailableAuthority == limited.ContactAndGripFraction,
        "whole-chassis .45 contact scale is not consumed inside the front-only authority");
    front.FrontLoadFraction = .76;
    const auto clamped = controller.Advance(front);
    Check(Close(clamped.ContactAndGripFraction, .60) && clamped.AvailableAuthority < 1.0,
        "load transfer is a ceiling, never a grip multiplier above nominal");
}

void LinearReattachmentUsesFrameMean()
{
    SimulationSteeringAuthority whole;
    SimulationSteeringAuthority pieces;
    const auto full = whole.Advance(Sample(.10));
    const auto left = pieces.Advance(Sample(.05));
    const auto right = pieces.Advance(Sample(.05));
    Check(full.Valid && full.Phase == SimulationSteeringPhase::Reattaching &&
        Close(full.EndAuthority, .60) && Close(full.MeanAuthority, .30) &&
        Close(right.EndAuthority, full.EndAuthority) &&
        Close((left.MeanAuthority + right.MeanAuthority)/2.0, full.MeanAuthority),
        "an admitted 6/s ramp integrates mean independently of two time partitions");
    const auto finishing = whole.Advance(Sample(.10));
    Check(finishing.Phase == SimulationSteeringPhase::Grounded &&
        finishing.EndAuthority == 1.0 && Close(finishing.MeanAuthority, 1.0 - 2.0 / 15.0),
        "frame mean accounts for the triangular shortfall when capacity is reached midframe");
    const auto nextEpoch = whole.Advance(Sample(.05, 15u, 109u));
    Check(nextEpoch.Phase == SimulationSteeringPhase::Reattaching && Close(nextEpoch.EndAuthority, .30),
        "a teleport/new contact epoch cannot inherit previously attached steering");
    whole.Suspend();
    Check(!whole.Readout().Valid, "inactive frame must not publish stale steering authority");
    Check(Close(whole.Advance(Sample(.05, 15u, 109u)).EndAuthority, .30),
        "pause recovery reattaches rather than jumping to full authority");
}

void ServiceReservation()
{
    SimulationSteeringAuthority controller;
    controller.Advance(Sample(.10));
    controller.Advance(Sample(.10));
    auto frame = Sample(.10);
    Brake(frame, 2, 1000.0, -600.0);
    const auto normal = controller.Advance(frame);
    Check(normal.Valid && Close(normal.FrontBrakeUsage, .60) &&
        Close(normal.UnusedBrakeAllowance, .80) && Close(normal.MeanAuthority, .80),
        "known three-four-five friction-circle case reserves same-frame brake share immediately");
    frame.FrontBrakeAppliedForce = 600.0;
    const auto reverse = controller.Advance(frame);
    Check(Close(reverse.UnusedBrakeAllowance, normal.UnusedBrakeAllowance),
        "longitudinal service direction does not change lateral steering remainder");
    frame.FrontBrakeAppliedForce = 1000.0;
    const auto saturated = controller.Advance(frame);
    Check(saturated.Valid && saturated.Phase == SimulationSteeringPhase::BrakeSaturated &&
        saturated.MeanAuthority == 0.0 && saturated.EndAuthority == 0.0,
        "a saturated front service request leaves no same-frame yaw authority");
    const auto released = controller.Advance(Sample(.05));
    Check(released.Valid && Close(released.EndAuthority, .30) && Close(released.MeanAuthority, .15),
        "brake release earns normal authority incrementally instead of snapping");
    auto invalid = Sample(.05);
    Brake(invalid, 1, 1000.0, 200.0);
    Check(!controller.Advance(invalid).Valid, "a stale or mismatched front-probe count cannot authorize torque");
    Brake(invalid, 2, 0.0, 1.0);
    Check(!controller.Advance(invalid).Valid, "nonzero force without capacity is inadmissible");
    Brake(invalid, 2, 100.0, 125.0);
    Check(!controller.Advance(invalid).Valid, "force above capacity cannot silently clamp malformed evidence");
    Brake(invalid, 2, 0.0, 0.0);
    Check(controller.Advance(invalid).Valid, "held pedal at standstill is not a used brake reservation");
    invalid.FrontThermalGrip = std::numeric_limits<double>::quiet_NaN();
    Check(!controller.Advance(invalid).Valid && !controller.Readout().Valid,
        "untrusted thermal readout clears the current torque authority");
}
} // namespace

int main()
{
    CoverageAndMotionEstimate();
    LinearReattachmentUsesFrameMean();
    ServiceReservation();
    std::cout << "Front steering budget: physical support, measured brake reservation and timed reattachment passed.\n";
    return EXIT_SUCCESS;
}
