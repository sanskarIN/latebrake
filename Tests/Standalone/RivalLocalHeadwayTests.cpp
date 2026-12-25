#include "AI/RivalLocalHeadway.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;

constexpr PilotCommand Upstream{.78, .13, false, false};

void Check(bool value, const char* description)
{
    if (!value)
    {
        std::cerr << "RivalLocalHeadway FAIL: " << description << '\n';
        std::exit(EXIT_FAILURE);
    }
}

bool Same(PilotCommand a, PilotCommand b)
{
    return a.Throttle == b.Throttle && a.Steering == b.Steering &&
        a.Brake == b.Brake && a.Arrived == b.Arrived;
}

RivalLocalHeadwaySample Sample(std::uint64_t sequence, double separation = 950.0,
    double rivalSpeed = 1500.0, double leaderSpeed = 1300.0, double decel = 500.0)
{
    constexpr double startX = -1900.0;
    return {0, {{startX, SouthY}, 0.0}, {{startX + separation, SouthY}, 0.0},
        {rivalSpeed, 0.0}, {leaderSpeed, 0.0}, .05, decel, 108u, sequence, true, true, false};
}

RivalLocalHeadwayDecision Following(RivalLocalHeadway& controller)
{
    const auto first = controller.Apply(Upstream, Sample(1));
    Check(first.Status == LocalHeadwayStatus::Observing && Same(first.Command, Upstream),
        "one reliable simultaneous observation cannot initiate a throttle authority");
    const auto second = controller.Apply(Upstream, Sample(2));
    Check(second.Status == LocalHeadwayStatus::Following &&
        second.BumperGap > 0.0 && second.BumperGap < second.DesiredGap &&
        second.Command.Throttle < Upstream.Throttle &&
        second.Command.Steering == Upstream.Steering && !second.Command.Brake &&
        !second.Command.Arrived, "closing headway may only reduce propulsion");
    const double expected = 200.0 + RivalLocalHeadway::HeadwaySeconds * 1500.0;
    Check(std::abs(second.DesiredGap - expected) < 1e-8,
        "time gap derives from measured incoming speed and a fixed physical buffer");
    return second;
}

void EpochAndStaleAdmission()
{
    RivalLocalHeadway controller;
    Following(controller);
    const auto duplicated = controller.Apply(Upstream, Sample(2));
    Check(duplicated.Status == LocalHeadwayStatus::Stale && Same(duplicated.Command, Upstream),
        "duplicate observation relinquishes the supplemental throttle cap");
    const auto regressed = controller.Apply(Upstream, Sample(1));
    Check(regressed.Status == LocalHeadwayStatus::Stale && Same(regressed.Command, Upstream),
        "out-of-order sequence cannot restore a retired cap");

    auto other = Sample(3);
    other.ActorKey = 88u;
    const auto handoff = controller.Apply(Upstream, other);
    Check(handoff.Status == LocalHeadwayStatus::Observing && Same(handoff.Command, Upstream),
        "different physically qualified leader inherits no observation count or throttle cap");
    other.Sequence = 4;
    Check(controller.Apply(Upstream, other).Status == LocalHeadwayStatus::Following,
        "two genuine samples can qualify the replacement leader");
    other.ActorKey = 0;
    other.Qualified = false;
    const auto missing = controller.Apply(Upstream, other);
    Check(missing.Status == LocalHeadwayStatus::Unavailable && Same(missing.Command, Upstream),
        "removing a leader never keeps stale headway authority");
    auto returned = Sample(8);
    returned.ActorKey = 88u;
    const auto observed = controller.Apply(Upstream, returned);
    Check(observed.Status == LocalHeadwayStatus::Observing && Same(observed.Command, Upstream),
        "return after absence requalifies from a single fresh observation");
}

void AuthorityBoundary()
{
    RivalLocalHeadway controller;
    Following(controller);
    auto observed = Sample(3);
    observed.Passing = true;
    const auto passing = controller.Apply(Upstream, observed);
    Check(passing.Status == LocalHeadwayStatus::BypassPassing && Same(passing.Command, Upstream),
        "explicit pass/return stage preserves the established pass command");
    observed.Passing = false;
    observed.Simulation = false;
    const auto arcade = controller.Apply(Upstream, observed);
    Check(arcade.Status == LocalHeadwayStatus::LegacyMode && Same(arcade.Command, Upstream),
        "Arcade route retains exact existing behavior independent of history");
    observed.Simulation = true;
    observed.Sequence = 4;
    const auto below = controller.Apply(Upstream, observed);
    Check(below.Status == LocalHeadwayStatus::Observing && Same(below.Command, Upstream),
        "Simulation reentry starts an independent observation epoch");

    controller.Reset();
    Following(controller);
    auto adjacent = Sample(3);
    adjacent.Leader.Position.Y += 500.0;
    const auto disqualified = controller.Apply(Upstream, adjacent);
    Check(disqualified.Status == LocalHeadwayStatus::Clear &&
        Same(disqualified.Command, Upstream),
        "nearby but disjoint swept lateral corridor cannot bound the rival's throttle");

    auto crossing = Sample(4);
    crossing.Leader.Position.Y += 420.0;
    crossing.LeaderVelocity.Y = -430.0;
    const auto swept = controller.Apply(Upstream, crossing);
    Check(swept.Status == LocalHeadwayStatus::Following && swept.Command.Throttle < Upstream.Throttle,
        "an observed lateral velocity entering the swept corridor does count");
    auto wrongFacing = Sample(5);
    wrongFacing.Leader.HeadingDegrees = 90.0;
    Check(controller.Apply(Upstream, wrongFacing).Status == LocalHeadwayStatus::UnsupportedGeometry,
        "a pose aimed toward another direction supplies no straight-line headway");
    controller.Reset();
    Following(controller);
    auto brake = Upstream;
    brake.Brake = true;
    brake.Throttle = 0.0;
    auto invalid = Sample(3);
    invalid.SafeDeceleration = std::numeric_limits<double>::quiet_NaN();
    const auto independent = controller.Apply(brake, invalid);
    Check(Same(independent.Command, brake), "invalid headway evidence cannot cancel existing brake authority");
}

void PhysicalDecelAndGradualRelease()
{
    RivalLocalHeadway weak;
    RivalLocalHeadway strong;
    weak.Apply(Upstream, Sample(1, 2950.0, 1000.0, 700.0, 15.0));
    strong.Apply(Upstream, Sample(1, 2950.0, 1000.0, 700.0, 650.0));
    const auto soft = weak.Apply(Upstream, Sample(2, 2950.0, 1000.0, 700.0, 15.0));
    const auto normal = strong.Apply(Upstream, Sample(2, 2950.0, 1000.0, 700.0, 650.0));
    Check(soft.TargetSpeed > 0.0 && soft.TargetSpeed < normal.TargetSpeed &&
        soft.Command.Throttle <= normal.Command.Throttle,
        "target derives from observed brake capacity, not a fixed braking assumption");

    RivalLocalHeadway release;
    auto previous = Following(release);
    bool grew = false;
    for (std::uint64_t frame = 3; frame <= 12; ++frame)
    {
        const auto clear = release.Apply(Upstream, Sample(frame, 2700.0, 1100.0, 1300.0, 650.0));
        const double step = clear.ThrottleCeiling - previous.ThrottleCeiling;
        Check(step >= 0.0 && step <= RivalLocalHeadway::ReleasePerSecond * .05 + 1e-9 &&
            clear.Command.Steering == Upstream.Steering,
            "accepted lead departure restores only a bounded throttle amount per elapsed time");
        grew |= step > 0.0;
        previous = clear;
    }
    Check(grew, "healthy qualified separation may recover the throttle ceiling");
}

} // namespace

int main()
{
    EpochAndStaleAdmission();
    AuthorityBoundary();
    PhysicalDecelAndGradualRelease();
    std::cout << "Rival local headway: physical projection, stale identity and authority checks passed.\n";
    return EXIT_SUCCESS;
}
