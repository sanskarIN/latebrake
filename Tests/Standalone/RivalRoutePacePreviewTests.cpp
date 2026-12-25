#include "AI/RivalRoutePacePreview.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;

constexpr PilotCommand Desired{.82, -.19, false, false};

void Check(bool ok, const char* description)
{
    if (!ok)
    {
        std::cerr << "RivalRoutePacePreview FAIL: " << description << '\n';
        std::exit(EXIT_FAILURE);
    }
}

bool Same(PilotCommand before, PilotCommand after)
{
    return before.Throttle == after.Throttle && before.Steering == after.Steering &&
        before.Brake == after.Brake && before.Arrived == after.Arrived;
}

RivalRoutePaceSample OnSegment(int next, double fromStart, double decel,
    double grip, double speed = 2300.0)
{
    const auto end = CircuitGate(next);
    const auto start = CircuitGate((next + CircuitGateCount - 1) % CircuitGateCount);
    const double length = std::hypot(end.X - start.X, end.Y - start.Y);
    const double ux = (end.X - start.X) / length;
    const double uy = (end.Y - start.Y) / length;
    return {next, {{start.X + fromStart * ux, start.Y + fromStart * uy},
        std::atan2(uy, ux) * 180.0 / std::acos(-1.0)}, speed, speed, .05,
        decel, grip, true, true};
}

void BoundaryWithoutRouteAuthority()
{
    RivalRoutePacePreview preview;
    auto sample = OnSegment(0, 2200.0, 340.0, .8);
    sample.Simulation = false;
    sample.SafeDeceleration = std::numeric_limits<double>::quiet_NaN();
    const auto arcade = preview.Apply(Desired, sample);
    Check(arcade.Status == RoutePaceStatus::LegacyMode && Same(arcade.Command, Desired),
        "Arcade bypass is exact and cannot inherit Simulation filtering");

    sample.Simulation = true;
    const auto invalid = preview.Apply(Desired, sample);
    Check(invalid.Status == RoutePaceStatus::InvalidObservation &&
        Same(invalid.Command, Desired), "invalid measured input falls back to prequalified original policy");
    auto badCommand = Desired;
    badCommand.Throttle = std::numeric_limits<double>::infinity();
    const auto bad = preview.Apply(badCommand, OnSegment(0, 2200.0, 350.0, .8));
    Check(bad.Status == RoutePaceStatus::InvalidObservation &&
        bad.Command.Throttle == 0.0 && !bad.Command.Arrived,
        "invalid requested propulsion does not escape the preview boundary");

    auto reverse = OnSegment(0, 2200.0, 350.0, .8);
    reverse.Pose.HeadingDegrees += 180.0;
    const auto backwards = preview.Apply(Desired, reverse);
    Check(backwards.Status != RoutePaceStatus::Applied && Same(backwards.Command, Desired),
        "wrong approach direction derives no pace from the unrelated road");
    auto offSlab = OnSegment(0, 2200.0, 350.0, .8);
    offSlab.Pose.Position.Y += 2000.0;
    const auto disabled = preview.Apply(Desired, offSlab);
    Check(disabled.Status != RoutePaceStatus::Applied && Same(disabled.Command, Desired),
        "off-slab observation cannot tag a fictional bend approach");

    auto arrived = Desired;
    arrived.Arrived = true;
    const auto formalArrival = preview.Apply(arrived, OnSegment(0, 2400.0, 280.0, .8));
    Check(Same(formalArrival.Command, arrived), "only the original route provides genuine arrival");
}

void DistinctForecastsAndExit()
{
    RivalRoutePacePreview preview;
    const auto weak = preview.Apply(Desired, OnSegment(1, 1850.0, 18.0, 1.0));
    Check(weak.Status == RoutePaceStatus::Applied &&
        weak.Limiting == RoutePaceConstraint::FollowingBend &&
        weak.FollowingBend < weak.CurrentBend && weak.FollowingBend > 1200.0 &&
        std::abs(weak.Ceiling - weak.FollowingBend) < 1.0e-7,
        "following short bend can dominate the present fast exit under truly weak braking");
    // Independent numerical oracle for the authored right-angle starter loop:
    // gate 1 incoming segment has 1,750 cm remaining; the outgoing
    // 5,600 cm extends distance to the next (1,250 cm/s) target.
    const double projected = std::sqrt(1250.0 * 1250.0 + 36.0 * (1750.0 + 5600.0 - 380.0));
    Check(std::abs(projected - weak.FollowingBend) < 1.0e-7,
        "following horizon uses actual route length and the measured brake input");
    Check(weak.Command.Steering == Desired.Steering &&
        weak.Command.Throttle <= Desired.Throttle && !weak.Command.Arrived,
        "ceiling only restricts longitudinal behaviour");

    preview.Reset();
    const auto exit = preview.Apply(Desired, OnSegment(0, 250.0, 430.0, .95));
    Check(exit.Status == RoutePaceStatus::Applied &&
        exit.Limiting == RoutePaceConstraint::PreviousBendExit &&
        exit.PreviousBendExit < exit.CurrentBend && exit.Ceiling == exit.PreviousBendExit,
        "early outbound sample carries the previous corner rather than instantly releasing pace");
    preview.Reset();
    const auto edge = preview.Apply(Desired, OnSegment(0, 960.0, 430.0, .95));
    preview.Reset();
    const auto beyond = preview.Apply(Desired, OnSegment(0, 960.01, 430.0, .95));
    Check(edge.PreviousBendExit > 0.0 && beyond.PreviousBendExit == 0.0,
        "the previous-bend term ends at the documented closed distance bound");
    preview.Reset();
    const auto far = preview.Apply(Desired, OnSegment(0, 1600.0, 430.0, .95));
    Check(far.Status == RoutePaceStatus::Applied &&
        far.Limiting != RoutePaceConstraint::PreviousBendExit,
        "exit restraint is spatial, not a permanent or global speed limit");
}

void ImmediateContractionAndSlowRelease()
{
    RivalRoutePacePreview preview;
    const auto strong = OnSegment(0, 3250.0, 550.0, 1.0, 2600.0);
    auto weak = strong;
    weak.SafeDeceleration = 130.0;
    weak.LateralGripFraction = .52;
    const auto dry = preview.Apply(Desired, strong);
    const auto changed = preview.Apply(Desired, weak);
    Check(dry.Status == RoutePaceStatus::Applied &&
        changed.Status == RoutePaceStatus::Applied && changed.Ceiling + 20 < dry.Ceiling,
        "deteriorating grip/braking contracts the ceiling immediately");
    for (int step = 0; step < 3; ++step)
    {
        const auto returned = preview.Apply(Desired, strong);
        Check(returned.Ceiling == changed.Ceiling, "a transient grip spike cannot immediately release pace");
    }
    double previous = changed.Ceiling;
    bool raised = false;
    for (int step = 0; step < 9; ++step)
    {
        const auto next = preview.Apply(Desired, strong);
        const double delta = next.Ceiling - previous;
        Check(delta >= 0.0 && delta <= RivalRoutePacePreview::RisePerSecond * strong.FrameSeconds + 1e-7 &&
            next.Ceiling <= dry.Ceiling && next.Command.Steering == Desired.Steering,
            "stable regained grip never raises pace faster than the elapsed-time bound");
        raised |= delta > 0.0;
        previous = next.Ceiling;
    }
    Check(raised, "held safe observations eventually relax the held ceiling");
    preview.Reset();
    Check(preview.Apply(Desired, strong).Ceiling == dry.Ceiling,
        "a fresh race/control epoch discards stale pace history");
}
} // namespace

int main()
{
    BoundaryWithoutRouteAuthority();
    DistinctForecastsAndExit();
    ImmediateContractionAndSlowRelease();
    std::cout << "Tracked two-bend rival pace: geometry, fallback, and elapsed release controls passed.\n";
    return EXIT_SUCCESS;
}
