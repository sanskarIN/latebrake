#include "Vehicles/SimulationAxleBrakes.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <initializer_list>
#include <limits>

namespace
{
using namespace latebrake;

void Require(bool test, const char* description)
{
    if (!test)
    {
        std::cerr << "SimulationAxleBrakes FAIL: " << description << '\n';
        std::exit(EXIT_FAILURE);
    }
}

bool Close(double a, double b, double tolerance = 1.0e-9)
{
    return std::abs(a - b) <= tolerance;
}

SimulationAxleBrakeFrame Frame(double speed, double dt, unsigned mask = 15,
    bool requested = true)
{
    SimulationAxleBrakeFrame frame{};
    frame.ContactSample.DeltaSeconds = dt;
    frame.ContactSample.PhysicsReady = true;
    for (unsigned slot = 0; slot < frame.ContactSample.Probes.size(); ++slot)
        frame.ContactSample.Probes[slot] = {(mask & (1u << slot)) != 0u, 40.0, 0.93};
    frame.ForwardCmPerSecond = speed;
    frame.MassKg = 1240.0;
    frame.FrontNormalFraction = 0.59;
    frame.HasNormalEstimate = true;
    frame.ServiceRequested = requested;
    GripLimitedBrakingSample cap{};
    cap.DeltaSeconds = dt;
    cap.ForwardCmPerSecond = speed;
    cap.MassKg = frame.MassKg;
    cap.ArcadeHandling = false;
    cap.ServiceBrakeHeld = requested;
    frame.ServiceCeiling = CalculateGripLimitedBraking(cap);
    return frame;
}

double Submit(SimulationAxleBrakes& system, const SimulationAxleBrakeProposal& proposal)
{
    Require(proposal.Valid && proposal.Receipt > 0 && system.HasPendingProposal(),
        "valid exact frame certificate and pending receipt");
    const double force = proposal.ChassisRequest.ForwardForce * proposal.ContactScale;
    Require(system.CommitSubmitted(proposal.Receipt, force), "matching submitted force commits");
    Require(!system.HasPendingProposal() && system.GetTelemetry().Valid,
        "commit consumes the pending receipt and exposes telemetry");
    return force;
}

void TestContactAndSignedWork()
{
    for (const double speed : {-4800.0, 4800.0})
    {
        for (const unsigned axle : {3u, 12u})
        {
            SimulationAxleBrakes system;
            const auto frame = Frame(speed, 0.05, axle);
            const auto proposal = system.Propose(frame);
            const auto& live = axle == 3u ? proposal.Front : proposal.Rear;
            const auto& absent = axle == 3u ? proposal.Rear : proposal.Front;
            Require(live.SupportingProbes == 2 && absent.SupportingProbes == 0,
                "the four real contacts map independently to the two channels");
            Require(Close(live.WeightShare, 1.0) && absent.WeightShare == 0.0 &&
                absent.AppliedForce == 0.0, "unsupported axle contributes no force");
            Require(Close(proposal.ContactScale, 0.45), "two-probe chassis scale, not an invented load");
            const auto submitted = Submit(system, proposal);
            Require(submitted * speed < 0.0, "direction follows measured speed, including reverse");
            Require(std::abs(submitted) <= std::abs(frame.ServiceCeiling.ForwardForce) * 0.45,
                "same service cap still bounds partial-contact force");

            // Independent SI kinetic-energy delta; does not reuse the
            // implementation's force-displacement or thermal equations.
            const double initialMetersPerSecond = speed / 100.0;
            const double finalMetersPerSecond = initialMetersPerSecond +
                (submitted / 100.0) * frame.ContactSample.DeltaSeconds / frame.MassKg;
            const double joules = 0.5 * frame.MassKg *
                (initialMetersPerSecond * initialMetersPerSecond -
                 finalMetersPerSecond * finalMetersPerSecond);
            const auto& committed = system.GetTelemetry();
            const auto& hot = axle == 3u ? committed.Front : committed.Rear;
            const auto& cold = axle == 3u ? committed.Rear : committed.Front;
            Require(joules > 0.0 && Close(hot.LastModeledWorkJoules, joules, 1.0e-6) &&
                Close(hot.AccumulatedModeledWorkJoules, joules, 1.0e-6),
                "recorded work matches only actual submitted force and time");
            Require(hot.RotorCelsius > cold.RotorCelsius &&
                cold.LastModeledWorkJoules == 0.0, "opposite axle did not invent heat or work");
        }
    }
}

void TestPressureClock()
{
    SimulationAxleBrakes one;
    SimulationAxleBrakes five;
    const auto whole = one.Propose(Frame(2500.0, 0.10));
    Submit(one, whole);
    SimulationAxleBrakeProposal last{};
    double summedFront = 0.0;
    double summedRear = 0.0;
    for (int i = 0; i < 5; ++i)
    {
        const auto part = five.Propose(Frame(2500.0, 0.02));
        Require(part.Front.EndPressure > last.Front.EndPressure &&
            part.Rear.EndPressure > last.Rear.EndPressure,
            "pressure builds monotonically on held service demand");
        summedFront += part.Front.MeanPressure / 5.0;
        summedRear += part.Rear.MeanPressure / 5.0;
        Submit(five, part);
        last = part;
    }
    Require(Close(whole.Front.EndPressure, last.Front.EndPressure) &&
        Close(whole.Rear.EndPressure, last.Rear.EndPressure) &&
        Close(whole.Front.MeanPressure, summedFront) &&
        Close(whole.Rear.MeanPressure, summedRear),
        "pressure endpoints and integrated mean depend on elapsed time, not step count");
    const auto released = five.Propose(Frame(2500.0, 0.03, 15u, false));
    Require(released.Front.EndPressure < last.Front.EndPressure &&
        released.Rear.EndPressure < last.Rear.EndPressure &&
        Submit(five, released) == 0.0, "release relaxes pressure but does not submit braking work");
}

void TestReceiptLifecycle()
{
    SimulationAxleBrakes system;
    const auto frame = Frame(4500.0, 0.05);
    Submit(system, system.Propose(frame));
    const auto accepted = system.GetTelemetry();
    auto pending = system.Propose(frame);
    Require(!system.Propose(frame).Valid && system.HasPendingProposal(),
        "cannot replace pending work with a new frame");
    Require(!system.CommitSubmitted(accepted.AcceptedReceipt, pending.ChassisRequest.ForwardForce) &&
        !system.CommitSubmitted(pending.Receipt, -pending.ChassisRequest.ForwardForce) &&
        !system.CommitSubmitted(pending.Receipt, 0.0) &&
        !system.CommitSubmitted(pending.Receipt, std::numeric_limits<double>::quiet_NaN()),
        "stale, wrong-sign, absent and nonfinite force do not consume a receipt");
    Require(system.GetTelemetry().AcceptedReceipt == accepted.AcceptedReceipt &&
        system.GetTelemetry().Front.AccumulatedModeledWorkJoules ==
            accepted.Front.AccumulatedModeledWorkJoules,
        "rejected work cannot change the committed thermal history");
    Require(!system.RejectUnsubmitted(accepted.AcceptedReceipt) &&
        system.RejectUnsubmitted(pending.Receipt) && !system.HasPendingProposal(),
        "dropping a frame requires its own exact receipt");
    for (int i = 0; i < 32; ++i)
    {
        pending = system.Propose(frame);
        Require(system.RejectUnsubmitted(pending.Receipt), "independent dropped frame is discarded");
    }
    Require(!system.GetTelemetry().Valid &&
        system.GetTelemetry().Front.RotorCelsius == accepted.Front.RotorCelsius,
        "dropped frames neither heat nor overwrite prior thermal state");
    system.Reset();
    const auto upcoming = system.Propose(frame);
    Require(upcoming.Receipt > pending.Receipt &&
        !system.CommitSubmitted(pending.Receipt, upcoming.ChassisRequest.ForwardForce),
        "reset preserves receipt monotonicity and rejects abandoned work");
    Require(system.GetTelemetry().Front.RotorCelsius == 25.0 &&
        system.GetTelemetry().Rear.AccumulatedModeledWorkJoules == 0.0,
        "race reset starts a fresh cold model");
}

void TestAirborneAndCooling()
{
    SimulationAxleBrakes system;
    for (int i = 0; i < 72; ++i)
        Submit(system, system.Propose(Frame(12000.0, 0.09)));
    const auto heated = system.GetTelemetry();
    const auto fresh = system.Propose(Frame(12000.0, 0.09));
    Require(fresh.Front.PadEfficiency < 1.0 && fresh.Rear.PadEfficiency <= 1.0,
        "modeled delivered heat can produce service-channel fade");
    Require(system.RejectUnsubmitted(fresh.Receipt), "inspection frame not physically submitted");
    const auto air = system.Propose(Frame(12000.0, 0.09, 1u));
    Require(air.Valid && air.Front.SupportingProbes == 1 && air.ContactScale == 0.0 &&
        Submit(system, air) == 0.0, "one contact is insufficient for braking");
    const auto cooled = system.GetTelemetry();
    Require(cooled.Front.LastModeledWorkJoules == 0.0 &&
        cooled.Rear.LastModeledWorkJoules == 0.0 &&
        cooled.Front.RotorCelsius < heated.Front.RotorCelsius,
        "no air braking work; accepted unpowered frame can cool the estimate");
    auto invalid = Frame(2500.0, 0.04);
    invalid.ContactSample.Probes[3].DistanceCm = std::numeric_limits<double>::quiet_NaN();
    Require(!system.Propose(invalid).Valid && !system.HasPendingProposal(),
        "malformed hit evidence fails closed");
    auto contradicted = Frame(2500.0, 0.04);
    contradicted.ServiceCeiling.ForwardForce *= -1.0;
    Require(!system.Propose(contradicted).Valid, "invalid force certificate cannot submit");
}
} // namespace

int main()
{
    TestContactAndSignedWork();
    TestPressureClock();
    TestReceiptLifecycle();
    TestAirborneAndCooling();
    std::cout << "Independent service-axle contact, receipt, pressure and work controls passed.\n";
    return EXIT_SUCCESS;
}
