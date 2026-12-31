#include "AI/RivalRoadEdgeReentry.h"
#include "AI/FleetLineAim.h"

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace
{
using namespace latebrake;

constexpr PilotCommand Nominal{0.75, 0.15, false, false};
constexpr double DT = 0.05;

void Check(bool ok, const char* text)
{
    if (ok) return;
    std::cerr << "RivalRoadEdgeReentry FAIL: " << text << '\n';
    std::exit(EXIT_FAILURE);
}

bool Same(PilotCommand a, PilotCommand b)
{
    return a.Throttle == b.Throttle && a.Steering == b.Steering &&
        a.Brake == b.Brake && a.Arrived == b.Arrived;
}

RivalRoadEdgeSample South(double y = -940.0, double speed = 900.0)
{
    return {{0, {{-1680.0, y}, 0.0}, {{2300.0, SouthY}, 0.0},
             {speed, 0.0}, {200.0, 0.0}, DT, 600.0, 17, 1,
             true, true, false}, 3, true, true, true, true};
}

RivalRoadEdgeSample North()
{
    auto sample = South();
    sample.Traffic.NextGate = 2;
    sample.Traffic.Rival = {{1680.0, 940.0}, 180.0};
    sample.Traffic.Leader = {{-2300.0, NorthY}, 180.0};
    sample.Traffic.RivalVelocity = {-900.0, 0.0};
    sample.Traffic.LeaderVelocity = {-200.0, 0.0};
    return sample;
}

void Advance(RivalRoadEdgeSample& s, double nextWorldYVelocity = 0.0)
{
    s.Traffic.Rival.Position.X += s.Traffic.RivalVelocity.X * DT;
    s.Traffic.Rival.Position.Y +=
        0.5 * DT * (s.Traffic.RivalVelocity.Y + nextWorldYVelocity);
    s.Traffic.RivalVelocity.Y = nextWorldYVelocity;
    s.Traffic.Leader.Position.X += s.Traffic.LeaderVelocity.X * DT;
    s.Traffic.Leader.Position.Y += s.Traffic.LeaderVelocity.Y * DT;
    ++s.Traffic.Sequence;
}

RivalRoadEdgeDecision ObserveUntilActive(
    RivalRoadEdgeReentry& policy, RivalRoadEdgeSample& s)
{
    for (int i = 0; i < 3; ++i)
    {
        const auto measured = policy.Apply(Nominal, s);
        Check(measured.Status == RoadEdgeReentryStatus::Observing &&
            Same(measured.Command, Nominal),
            "seed and less than 0.15s contiguous infield observation cannot steer");
        Advance(s);
    }
    return policy.Apply(Nominal, s);
}

void ReturnAndConfirmOnRealSouthAsphalt()
{
    RivalRoadEdgeReentry planner;
    auto sample = South();
    auto decision = ObserveUntilActive(planner, sample);
    Check(decision.Status == RoadEdgeReentryStatus::Reentering &&
          decision.Command.Steering < 0.0 && decision.Command.Throttle <= 0.38 &&
          !decision.Command.Brake && !decision.Command.Arrived &&
          std::abs(decision.InwardOverrunCm - 60.0) < 1.0e-8 &&
          FleetLanePoseFitsSlab({decision.Target, 0.0}, 1),
          "qualified south infield drift returns inward to the actual padded asphalt lane");

    for (int step = 0; step < 20; ++step)
    {
        Advance(sample, -380.0);
        sample.OffPavement = sample.Traffic.Rival.Position.Y > -1260.0;
        decision = planner.Apply(Nominal, sample);
    }
    bool returned = decision.Status == RoadEdgeReentryStatus::Returned;
    for (int frame = 0; frame < 7; ++frame)
    {
        Advance(sample, 0.0);
        sample.OffPavement = false;
        decision = planner.Apply(Nominal, sample);
        if (decision.Status == RoadEdgeReentryStatus::Returned)
        {
            returned = true;
            Check(decision.SettledSeconds >= 0.20 - 1.0e-9 &&
                Same(decision.Command, Nominal),
                "observed full asphalt support ends guidance with the original route command");
        }
    }
    Check(returned, "a shallow physically traversed shoulder can complete without a teleport");

    Advance(sample);
    const auto finished = planner.Apply(Nominal, sample);
    Check(Same(finished.Command, Nominal), "completed pass does not retain an override");
}

void ReversedGeometryAndUnqualifiedShoulders()
{
    RivalRoadEdgeReentry northPolicy;
    auto north = North();
    const auto opposite = ObserveUntilActive(northPolicy, north);
    Check(opposite.Status == RoadEdgeReentryStatus::Reentering &&
          opposite.Target.Y > north.Traffic.Rival.Position.Y &&
          FleetLanePoseFitsSlab({opposite.Target, 180.0}, 2),
          "opposite direction uses the real north inner asphalt edge, not a hardcoded south target");

    RivalRoadEdgeReentry rejected;
    auto outer = South(-2710.0);
    Check(rejected.Apply(Nominal, outer).Status ==
          RoadEdgeReentryStatus::OutsideSupportedShoulder,
          "outer authored barrier shoulder cannot qualify as an infield return");
    rejected.Reset();
    auto deep = South(-420.0);
    Check(rejected.Apply(Nominal, deep).Status ==
          RoadEdgeReentryStatus::OutsideSupportedShoulder,
          "deep infield is not a guessed shortcut");
    rejected.Reset();
    auto nearGate = South();
    nearGate.Traffic.Rival.Position.X = 1300.0;
    Check(rejected.Apply(Nominal, nearGate).Status ==
          RoadEdgeReentryStatus::OutsideSupportedShoulder,
          "approaching the actual turn keeps the original path planner");
}

void BoundedAuthorityAndEvidence()
{
    RivalRoadEdgeReentry policy;
    auto fast = South(-940.0, 1750.0);
    const auto slow = ObserveUntilActive(policy, fast);
    Check(slow.Status == RoadEdgeReentryStatus::TooFast &&
          slow.Command.Steering == Nominal.Steering &&
          slow.Command.Throttle <= 0.20 && !slow.Command.Brake,
          "high-speed excursion may only reduce propulsion before new steering is safe");

    policy.Reset();
    auto blocked = South();
    blocked.Traffic.Leader = {{-600.0, -1370.0}, 0.0};
    blocked.Traffic.LeaderVelocity = {};
    const auto conflict = ObserveUntilActive(policy, blocked);
    Check(conflict.Status == RoadEdgeReentryStatus::TrafficBlocked &&
          Same(conflict.Command, Nominal),
          "only a player-clear candidate can replace the original steering request");

    policy.Reset();
    auto sample = South();
    Check(ObserveUntilActive(policy, sample).Status == RoadEdgeReentryStatus::Reentering,
          "safety controls begin with a genuinely eligible assist");
    Advance(sample, -200.0);
    const PilotCommand brake{0.0, 0.54, true, false};
    Check(Same(policy.Apply(brake, sample).Command, brake),
          "an earlier traffic or corner brake keeps its exact command");
    const auto repeated = policy.Apply(Nominal, sample);
    Check(repeated.Status == RoadEdgeReentryStatus::Unavailable &&
          Same(repeated.Command, Nominal), "a repeated sample cannot retain steering authority");

    policy.Reset();
    auto stationaryLateral = South(-940.0, 320.0);
    auto bounded = ObserveUntilActive(policy, stationaryLateral);
    for (int frame = 0; frame < 42 &&
         bounded.Status != RoadEdgeReentryStatus::Expired; ++frame)
    {
        Advance(stationaryLateral);
        bounded = policy.Apply(Nominal, stationaryLateral);
    }
    Check(bounded.Status == RoadEdgeReentryStatus::Expired &&
          Same(bounded.Command, Nominal),
          "persistent measured excursion cannot retain guidance past its finite two-second window");
    Advance(stationaryLateral);
    Check(policy.Apply(Nominal, stationaryLateral).Status == RoadEdgeReentryStatus::Expired,
          "one expired infield assistance cannot re-arm on the same straight");
    policy.Reset();
    sample = South();
    Check(ObserveUntilActive(policy, sample).Status == RoadEdgeReentryStatus::Reentering,
          "unknown-player test starts with actual advisory control");
    Advance(sample);
    sample.Traffic.ActorKey = 0;
    Check(policy.Apply(Nominal, sample).Status == RoadEdgeReentryStatus::Unavailable,
          "loss of real player observation immediately returns to original traffic authority");

    policy.Reset();
    sample = South();
    sample.GroundProbes = 1;
    Check(policy.Apply(Nominal, sample).Status == RoadEdgeReentryStatus::Unavailable,
          "an airborne/one-probe chassis is not grounded proof");
    sample.GroundProbes = 4;
    sample.Traffic.Simulation = false;
    const auto arcade = policy.Apply(Nominal, sample);
    Check(arcade.Status == RoadEdgeReentryStatus::Legacy &&
          Same(arcade.Command, Nominal), "Arcade steering and propulsion are bit-identical");
}
} // namespace

int main()
{
    ReturnAndConfirmOnRealSouthAsphalt();
    ReversedGeometryAndUnqualifiedShoulders();
    BoundedAuthorityAndEvidence();
    std::cout << "Rival authored shallow infield reentry passed.\n";
    return EXIT_SUCCESS;
}
