#include "AI/FleetLineAim.h"
#include "AI/RivalObservedSectorPace.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;
using Phase = ObservedSectorPhase;
constexpr double Dt = 0.05;
constexpr PilotCommand Drive{0.84, 0.16, false, false};

void Check(bool condition, const char* failure)
{
    if (!condition)
    {
        std::cerr << "RivalObservedSectorPace FAIL: " << failure << '\n';
        std::exit(EXIT_FAILURE);
    }
}

bool Same(PilotCommand a, PilotCommand b)
{
    return a.Throttle == b.Throttle && a.Steering == b.Steering &&
        a.Brake == b.Brake && a.Arrived == b.Arrived;
}

struct CourseTimeline final
{
    int NextGate = -1;
    std::uint64_t Frame = 70;
    double Clock = 1.0;
    RivalSectorPaceEpoch Epoch{17, 31};
    bool Simulation = true;

    template <class Observer>
    void Boundary(Observer& observer, int gate)
    {
        Clock += Dt;
        NextGate = (gate + 1) % CircuitGateCount;
        observer.OnVerifiedBoundary({gate, NextGate, ++Frame, Clock, Epoch, Simulation});
    }

    template <class Observer>
    void OtherSectors(Observer& observer)
    {
        // These are legitimate elapsed boundary signals without telemetry;
        // no inferred samples or pace reference must result for them.
        for (int i = 2; i < CircuitGateCount + 1; ++i)
        {
            Clock += 3.0;
            Boundary(observer, i % CircuitGateCount);
        }
    }

    RivalSectorPaceFrame Sample(double phase, double pace, bool busy = false,
                                bool grounded = true)
    {
        Clock += Dt;
        const auto road = DescribeFleetIncomingStraight(NextGate);
        const auto position = FleetLaneWorld(road, (phase - 1.0) * road.LengthCm, 0.0);
        return {NextGate, ++Frame, Epoch, Clock, Dt, {position, road.Heading},
                {road.Forward.X * pace, road.Forward.Y * pace}, 820.0,
                Simulation, grounded, busy};
    }
};

void Visit(RivalSectorPaceHistory& history, CourseTimeline& course,
    int steps = 60, int busyFrame = -1, bool reversal = false, bool assisted = false)
{
    const auto road = DescribeFleetIncomingStraight(course.NextGate);
    const double speed = road.LengthCm / (steps * Dt);
    for (int i = 1; i < steps; ++i)
    {
        const double phase = static_cast<double>(i) / steps;
        if (reversal && i == 27)
        {
            // Individual negative increments are below the hard frame
            // jump bound; accumulated backwards progress still taints it.
            for (int j = 1; j <= 5; ++j)
                history.Observe(course.Sample(phase - j * 0.006, speed));
        }
        history.Observe(course.Sample(phase, speed, i == busyFrame));
        if (assisted && i == 32) history.ExcludeAssistedVisit();
    }
    course.Boundary(history, course.NextGate);
}

void BaselineVisit(RivalObservedSectorPace& model, CourseTimeline& course, int steps)
{
    const auto road = DescribeFleetIncomingStraight(course.NextGate);
    const double speed = road.LengthCm / (steps * Dt);
    for (int i = 1; i < steps; ++i)
    {
        const auto evidence = model.Apply(Drive,
            course.Sample(static_cast<double>(i) / steps, speed));
        Check(Same(evidence.Command, Drive), "uncalibrated capture leaves the actual command alone");
    }
    course.Boundary(model, course.NextGate);
}
} // namespace

int main()
{
    using namespace latebrake;
    {
        RivalSectorPaceHistory capture;
        CourseTimeline course;
        course.Boundary(capture, 0);
        Visit(capture, course);
        const auto first = capture.Profile(1);
        Check(first.CleanVisits == 1 && !first.Ready, "one complete verified visit is insufficient");
        course.OtherSectors(capture);
        Visit(capture, course, 61);
        const auto clean = capture.Profile(1);
        Check(clean.Ready && clean.CleanVisits == 2 && clean.MeanSectorSeconds > 2.9,
            "two comparable measured trips across same verified sector allow pace advice");
        for (double speed : clean.PaceCmS)
            Check(std::abs(speed - 3600.0 / (61.0 * Dt)) < 1.0,
                "within each actual spatial bin use a measured speed, not average race time");
        Check(!capture.Profile(2).Ready, "unobserved sector is not fabricated from another sector");

        RivalSectorMotion situation{true, true, 0.145, 3600.0, 2300.0};
        const auto faded = PlanMeasuredSectorPace(clean, situation, 360.0);
        const auto fresh = PlanMeasuredSectorPace(clean, situation, 1250.0);
        Check(faded.Available && fresh.Available && faded.AheadCm > 90.0 &&
              faded.AdvisorySpeedCmS < fresh.AdvisorySpeedCmS &&
              faded.ThrottleCeiling <= fresh.ThrottleCeiling,
            "same real measured landmarks with worse braking never authorize a later throttle lift");
        situation.ForwardCmS = 850.0;
        Check(PlanMeasuredSectorPace(clean, situation, 1250.0).ThrottleCeiling == 1.0,
            "an advisory never tries to catch up to an old measured profile");
        Check(!PlanMeasuredSectorPace(clean, situation,
            std::numeric_limits<double>::quiet_NaN()).Available,
            "missing physical deceleration has no advisory authority");
    }
    {
        RivalSectorPaceHistory capture;
        CourseTimeline course;
        course.Boundary(capture, 0);
        Visit(capture, course);
        for (int i = 0; i < 3; ++i)
        {
            course.OtherSectors(capture);
            Visit(capture, course, 60, i == 0 ? 30 : -1, i == 1, i == 2);
        }
        Check(capture.Profile(1).CleanVisits == 1 && !capture.Profile(1).Ready,
            "traffic, cumulative reversal and assisted visits never calibrate timing");
        course.OtherSectors(capture);
        Visit(capture, course, 38);
        Check(!capture.Profile(1).Ready,
            "recent completed visits with sharply different elapsed/pace cannot unlock throttle advice");
        course.OtherSectors(capture);
        ++course.Epoch.Placement;
        capture.Observe(course.Sample(0.21, 1000.0));
        Check(capture.Profile(1).CleanVisits == 0,
            "unexpected body relocation clears old calibration and does not create a boundary");
    }
    {
        RivalSectorPaceHistory capture;
        CourseTimeline course;
        course.Boundary(capture, 0);
        Visit(capture, course, 60);
        course.OtherSectors(capture);
        Visit(capture, course, 44);
        const auto inconsistent = capture.Profile(1);
        Check(inconsistent.CleanVisits == 2 && !inconsistent.Ready,
              "two genuinely clean but incomparable elapsed or speeds remain evidence only");
    }
    {
        RivalObservedSectorPace model;
        CourseTimeline course;
        course.Boundary(model, 0);
        BaselineVisit(model, course, 60);
        course.OtherSectors(model);
        BaselineVisit(model, course, 61);
        Check(model.Profile(1).Ready, "controller owns same valid physical profile");
        course.OtherSectors(model);

        for (int i = 1; i <= 7; ++i)
            model.Apply(Drive, course.Sample(i / 60.0, 1200.0));
        const auto confirm = model.Apply(Drive, course.Sample(0.145, 2230.0));
        Check(confirm.Phase == Phase::Confirming && Same(confirm.Command, Drive),
            "overrun first needs contiguous measured confirmation");
        const auto applied = model.Apply(Drive, course.Sample(0.170, 2230.0));
        Check(applied.Phase == Phase::Metering && applied.Command.Throttle < Drive.Throttle &&
              applied.Command.Steering == Drive.Steering && !applied.Command.Brake,
            "clean repeatable sector removes observed excess throttle only");
        const PilotCommand emergency{0.0, -0.63, true, false};
        const auto busy = model.Apply(emergency, course.Sample(0.195, 2230.0, true));
        Check(busy.Phase == Phase::Busy && Same(busy.Command, emergency),
            "actual emergency brake and steering remain authoritative");
        const auto spoiled = model.Apply(Drive, course.Sample(0.220, 2230.0));
        Check(Same(spoiled.Command, Drive) && spoiled.Phase == Phase::Unavailable,
            "busy visit cannot restart a learned advisory after one clear-looking frame");

        course.Simulation = false;
        const auto legacy = model.Apply(Drive, course.Sample(0.245, 2230.0));
        Check(legacy.Phase == Phase::Legacy && Same(legacy.Command, Drive),
              "Arcade exactly passes the command through and discards active memory");
    }
    {
        RivalSectorPaceHistory capture;
        CourseTimeline course;
        course.Boundary(capture, 0);
        auto one = course.Sample(0.14, 1200.0);
        capture.Observe(one);
        capture.Observe(one);
        Check(!capture.EligibleCurrentVisit(1), "duplicate world callback cannot provide new coverage");
        capture.OnVerifiedBoundary({3, 1, one.Frame + 1, one.LiveClock + Dt, course.Epoch, true});
        Check(!capture.Profile(1).Ready, "non-successor event cannot certify a measured sector");
    }
    return EXIT_SUCCESS;
}
