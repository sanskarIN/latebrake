#include "AI/RivalPassReturnStrategy.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;

constexpr PilotCommand Route{.64, -.10, false, false};
constexpr RivalPassOutput Existing{{.59, .29, false, false}, true, 420.0};
constexpr RivalPassOutput None{Route, false, 0.0};

void Check(bool success, const char* message)
{
    if (!success)
    {
        std::cerr << "RivalPassReturnStrategy FAIL: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

bool EqualPilot(PilotCommand a, PilotCommand b)
{
    return a.Throttle == b.Throttle && a.Steering == b.Steering &&
        a.Brake == b.Brake && a.Arrived == b.Arrived;
}

RivalPassReturnSample Frame(double playerAhead, double playerSpeed = 1600.0,
    double x = -1100.0, bool simulation = true)
{
    return {{.05, 0, {x, SouthY + 420.0}, {x + playerAhead, SouthY},
        0.0, 1600.0, 0.0, playerSpeed, 0.0, true, true}, simulation};
}

void StartObserved(RivalPassReturnStrategy& policy)
{
    const auto observe = policy.Apply(Route, Existing, Frame(1800.0));
    Check(observe.Phase == RivalPassReturnPhase::ObservingPass &&
        observe.Output.Passing && EqualPilot(observe.Output.Command, Existing.Command) &&
        observe.Output.TargetLaneOffsetCm == Existing.TargetLaneOffsetCm,
        "only an existing authorized pass seeds return; active command is untouched");
}

void NoNewAuthority()
{
    RivalPassReturnStrategy policy;
    const auto arcade = policy.Apply(Route, Existing, Frame(1800.0, 1600.0, -1100.0, false));
    Check(arcade.Phase == RivalPassReturnPhase::Legacy && arcade.Output.Passing &&
        arcade.Output.TargetLaneOffsetCm == Existing.TargetLaneOffsetCm &&
        EqualPilot(arcade.Output.Command, Existing.Command), "arcade exact pass bypass");
    const auto idle = policy.Apply(Route, None, Frame(-1500.0));
    Check(idle.Phase == RivalPassReturnPhase::Legacy && !idle.Output.Passing &&
        EqualPilot(idle.Output.Command, Route), "a free lane and safe rear gap do not invent a pass");

    StartObserved(policy);
    policy.Reset();
    const auto reset = policy.Apply(Route, None, Frame(-1100.0));
    Check(!reset.Output.Passing, "explicit reset cannot use old lateral commitment");
}

void ProjectionAndDwell()
{
    RivalPassReturnStrategy policy;
    StartObserved(policy);
    const auto active = policy.Apply(Route, None, Frame(-770.0, 2160.0));
    Check(active.Phase == RivalPassReturnPhase::HoldingLane &&
        active.Output.Passing && active.Output.TargetLaneOffsetCm == 420.0 &&
        active.Output.Command.Throttle <= Route.Throttle,
        "current rear clearance is inadequate if a faster car closes within the horizon");

    // The first .15 s is deliberately below the independent .25 s contract.
    for (int i = 0; i < 3; ++i)
    {
        const auto held = policy.Apply(Route, None, Frame(-1150.0));
        Check(held.Phase == RivalPassReturnPhase::HoldingLane &&
            held.Output.TargetLaneOffsetCm == 420.0, "safe snapshots must earn a continuous dwell");
    }
    auto returned = active;
    for (int i = 0; i < 5 && returned.Phase != RivalPassReturnPhase::Returning; ++i)
        returned = policy.Apply(Route, None, Frame(-1150.0));
    Check(returned.Phase == RivalPassReturnPhase::Returning && returned.Output.Passing,
        "sustained clear rear corridor progresses to a controlled return");
    const auto next = policy.Apply(Route, None, Frame(-1150.0));
    const double change = std::abs(next.Output.TargetLaneOffsetCm - returned.Output.TargetLaneOffsetCm);
    Check(next.Phase == RivalPassReturnPhase::Returning && change > 0.0 &&
        change <= RivalPassReturnStrategy::ReturnRateCmPerSecond * .05 + 1e-8 &&
        std::abs(next.Output.TargetLaneOffsetCm) < std::abs(returned.Output.TargetLaneOffsetCm) &&
        next.Output.Command.Throttle <= Route.Throttle,
        "return advances monotonically toward center at the fixed bound without acceleration authority");

    const auto blocked = policy.Apply(Route, None, Frame(-775.0, 2190.0));
    Check(blocked.Phase == RivalPassReturnPhase::HoldingLane && blocked.Output.Passing &&
        std::abs(blocked.Output.TargetLaneOffsetCm - next.Output.TargetLaneOffsetCm) < 1e-8,
        "a newly closing opponent halts the return without abruptly jumping laterally");
}

void MeasuredCompletion()
{
    RivalPassReturnStrategy policy;
    StartObserved(policy);
    auto frame = Frame(-1400.0);
    auto decision = policy.Apply(Route, None, frame);
    for (int i = 0; i < 50 && decision.Phase != RivalPassReturnPhase::Completed; ++i)
    {
        Check(decision.Output.Passing, "clear measured recenter does not retire before completion");
        frame.Motion.Rival.Y = SouthY + decision.Output.TargetLaneOffsetCm;
        decision = policy.Apply(Route, None, frame);
    }
    Check(decision.Phase == RivalPassReturnPhase::Completed &&
        !decision.Output.Passing && !decision.Output.Command.Arrived,
        "measured center ends only the pass extension, not the race gate");
    const auto retried = policy.Apply(Route, Existing, Frame(1700.0));
    Check(retried.Phase == RivalPassReturnPhase::Completed && !retried.Output.Passing,
        "a still-current gate may not repeat a completed small return");
}

void FailClosedAndNoGateMutation()
{
    RivalPassReturnStrategy policy;
    StartObserved(policy);
    auto held = policy.Apply(Route, None, Frame(-775.0, 2190.0));
    Check(held.Output.Passing, "setup enters guarded lane hold");
    for (int i = 0; i < 28; ++i)
        held = policy.Apply(Route, None, Frame(-775.0, 2190.0));
    Check(!held.Output.Passing && !held.Output.Command.Arrived,
        "continued threat cannot hold the override indefinitely or earn a gate");
    const auto retired = policy.Apply(Route, None, Frame(-1200.0));
    Check(!retired.Output.Passing && !retired.Output.Command.Arrived,
        "passing timeout cannot reactivate on the same receipt/straight");

    policy.Reset();
    StartObserved(policy);
    Check(policy.Apply(Route, None, Frame(-775.0, 2190.0)).Output.Passing,
        "malformed-frame control starts while a lane hold is live");
    auto malformed = Frame(-1200.0);
    malformed.Motion.Player.Y = std::numeric_limits<double>::quiet_NaN();
    const auto invalid = policy.Apply(Route, None, malformed);
    Check(!invalid.Output.Passing && !invalid.Output.Command.Arrived &&
        invalid.Output.Command.Throttle == 0.0,
        "invalid physics evidence cannot retain propulsion or synthetic progress");

    policy.Reset();
    StartObserved(policy);
    auto turn = Frame(-1050.0);
    turn.Motion.NextGate = 1;
    const auto actualNext = policy.Apply(Route, None, turn);
    Check(!actualNext.Output.Passing && !actualNext.Output.Command.Arrived,
        "a changed gate cannot inherit an old lateral override");

    policy.Reset();
    StartObserved(policy);
    const auto shortRunway = policy.Apply(Route, None, Frame(-1100.0, 1600.0, EastX - 100.0));
    Check(!shortRunway.Output.Passing && !shortRunway.Output.Command.Arrived,
        "corner exhaustion stops the override instead of modifying the physical gate");
}
} // namespace

int main()
{
    NoNewAuthority();
    ProjectionAndDwell();
    FailClosedAndNoGateMutation();
    MeasuredCompletion();
    std::cout << "Simulation pass return: provenance, projection, dwell, abort and gate controls passed.\n";
    return EXIT_SUCCESS;
}
