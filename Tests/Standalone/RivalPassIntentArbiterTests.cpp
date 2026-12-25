#include "AI/RivalPassIntentArbiter.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;

constexpr PilotCommand Route{0.74, -0.15, false, false};
constexpr RivalPassOutput Proposal{{0.62, 0.30, false, false}, true, 440.0};
constexpr RivalPassOutput NoProposal{Route, false, 0.0};
constexpr double Step = 0.05;

void Check(bool ok, const char* context)
{
    if (ok) return;
    std::cerr << "RivalPassIntentArbiter FAIL: " << context << '\n';
    std::exit(EXIT_FAILURE);
}

bool Same(PilotCommand a, PilotCommand b)
{
    return a.Throttle == b.Throttle && a.Steering == b.Steering &&
        a.Brake == b.Brake && a.Arrived == b.Arrived;
}

bool Same(RivalPassOutput a, RivalPassOutput b)
{
    return Same(a.Command, b.Command) && a.Passing == b.Passing &&
        a.TargetLaneOffsetCm == b.TargetLaneOffsetCm;
}

RivalLocalHeadwaySample Scenario(bool simulation = true)
{
    return {0, {{-1200.0, SouthY}, 0.0}, {{530.0, SouthY - 130.0}, 0.0},
        {1800.0, 0.0}, {1300.0, 50.0}, Step, 600.0, 17, 1,
        simulation, true, false};
}

void Advance(RivalLocalHeadwaySample& sample, double lateralAcceleration = 800.0)
{
    sample.Rival.Position.X += sample.RivalVelocity.X * Step;
    sample.Leader.Position.X += sample.LeaderVelocity.X * Step;
    const double nextVelocity = sample.LeaderVelocity.Y + lateralAcceleration * Step;
    sample.Leader.Position.Y += 0.5 * Step *
        (sample.LeaderVelocity.Y + nextVelocity);
    sample.LeaderVelocity.Y = nextVelocity;
    ++sample.Sequence;
}

RivalLocalHeadwaySample SeedTrend(RivalPassIntentArbiter& arbiter)
{
    auto sample = Scenario();
    for (int frame = 0; frame < 3; ++frame)
    {
        const auto result = arbiter.Apply(Route, Proposal, sample, false);
        Check(result.Disposition == PassIntentDisposition::Observing &&
              Same(result.Output, Proposal),
              "optional arbitration does not invent or remove a proposal during acquisition");
        Advance(sample);
    }
    return sample;
}

void AcceleratingForecastResolvesOnlyNewHazard()
{
    RivalPassIntentArbiter arbiter;
    auto sample = SeedTrend(arbiter);
    const auto veto = arbiter.Apply(Route, Proposal, sample, false);
    Check(veto.Disposition == PassIntentDisposition::Veto &&
          !veto.Output.Passing && veto.Output.Command.Throttle == Proposal.Command.Throttle &&
          veto.Output.Command.Steering == Route.Steering && !veto.Output.Command.Brake &&
          !veto.Output.Command.Arrived,
          "bounded measured acceleration vetoes an uncommitted proposal without adding brake");

    arbiter.Reset();
    sample = SeedTrend(arbiter);
    const auto abort = arbiter.Apply(Route, Proposal, sample, true);
    Check(abort.Disposition == PassIntentDisposition::Abort &&
          !abort.Output.Passing && abort.Output.Command.Brake &&
          abort.Output.Command.Throttle == 0.0 &&
          abort.Output.Command.Steering == Route.Steering &&
          !abort.Output.Command.Arrived,
          "committed approach to the new predicted hazard uses existing route steering and brake");

    // Match the accelerated case's final pose and velocity exactly but
    // backfill a measured constant-velocity trajectory instead.
    const auto sameEndpoint = sample;
    auto constant = Scenario();
    constant.Leader.Position.Y = sameEndpoint.Leader.Position.Y - 3.0 * Step * 170.0;
    constant.LeaderVelocity.Y = 170.0;
    arbiter.Reset();
    for (int frame = 0; frame < 3; ++frame)
    {
        arbiter.Apply(Route, Proposal, constant, false);
        Advance(constant, 0.0);
    }
    Check(std::abs(constant.Leader.Position.Y - sameEndpoint.Leader.Position.Y) < 1e-9 &&
          constant.LeaderVelocity.Y == sameEndpoint.LeaderVelocity.Y,
          "control compares equal final measured lead pose and velocity");
    const auto steady = arbiter.Apply(Route, Proposal, constant, false);
    Check(steady.Disposition == PassIntentDisposition::Clear &&
          Same(steady.Output, Proposal),
          "equivalent final kinematics with no sustained acceleration stays with legacy");
}

void StaleTeleportAndActorChangeDiscardIntent()
{
    RivalPassIntentArbiter arbiter;
    auto sample = SeedTrend(arbiter);
    Check(arbiter.Apply(Route, Proposal, sample, false).Disposition ==
          PassIntentDisposition::Veto, "stale control starts with a real veto");
    const auto repeat = arbiter.Apply(Route, Proposal, sample, true);
    Check(repeat.Disposition == PassIntentDisposition::Unavailable &&
          Same(repeat.Output, Proposal), "stale frame cannot replay old acceleration");
    --sample.Sequence;
    const auto regressed = arbiter.Apply(Route, Proposal, sample, false);
    Check(regressed.Disposition == PassIntentDisposition::Unavailable &&
          Same(regressed.Output, Proposal), "older sequence cannot prewarm arbiter");

    arbiter.Reset();
    sample = SeedTrend(arbiter);
    sample.Leader.Position.Y -= 200.0; // still on same authored slab
    const auto jump = arbiter.Apply(Route, Proposal, sample, false);
    Check(jump.Disposition == PassIntentDisposition::Observing &&
          Same(jump.Output, Proposal),
          "within-slab position jump is not evidence of sustained side acceleration");

    arbiter.Reset();
    sample = SeedTrend(arbiter);
    sample.ActorKey = 18;
    const auto replaced = arbiter.Apply(Route, Proposal, sample, true);
    Check(replaced.Disposition == PassIntentDisposition::Observing &&
          Same(replaced.Output, Proposal), "replacement player gets a fresh observation window");
    sample.ActorKey = 0;
    const auto missing = arbiter.Apply(Route, Proposal, sample, true);
    Check(missing.Disposition == PassIntentDisposition::Unavailable &&
          Same(missing.Output, Proposal), "missing actor yields back to existing traffic guards");
}

void ArcadeAndNoAuthority()
{
    RivalPassIntentArbiter arbiter;
    auto sample = SeedTrend(arbiter);
    sample.Simulation = false;
    auto arcade = arbiter.Apply(Route, Proposal, sample, true);
    Check(arcade.Disposition == PassIntentDisposition::Legacy &&
          Same(arcade.Output, Proposal), "Arcade exactly preserves the existing pass command");
    sample.Simulation = true;
    const auto afterArcade = arbiter.Apply(Route, Proposal, sample, true);
    Check(afterArcade.Disposition == PassIntentDisposition::Observing &&
          Same(afterArcade.Output, Proposal), "Arcade transition cannot retain old trend");

    arbiter.Reset();
    sample = SeedTrend(arbiter);
    Check(Same(arbiter.Apply(Route, NoProposal, sample, false).Output, NoProposal),
          "proven acceleration cannot create a pass");

    arbiter.Reset();
    sample = SeedTrend(arbiter);
    auto blocked = Proposal;
    blocked.Command.Brake = true;
    blocked.Command.Throttle = 0.0;
    Check(Same(arbiter.Apply(Route, blocked, sample, true).Output, blocked),
          "existing brake is never removed or steered by optional arbitration");

    arbiter.Reset();
    auto far = Scenario();
    far.Leader.Position.X += 1350.0;
    for (int frame = 0; frame < 3; ++frame)
    {
        arbiter.Apply(Route, Proposal, far, false);
        Advance(far);
    }
    const auto clearDistance = arbiter.Apply(Route, Proposal, far, true);
    Check(clearDistance.Disposition == PassIntentDisposition::Clear &&
          Same(clearDistance.Output, Proposal),
          "acceleration without simultaneous longitudinal overlap cannot abort");
}
} // namespace

int main()
{
    AcceleratingForecastResolvesOnlyNewHazard();
    StaleTeleportAndActorChangeDiscardIntent();
    ArcadeAndNoAuthority();
    std::cout << "Measured lateral acceleration pass arbitration passed.\n";
    return EXIT_SUCCESS;
}
