#include "AI/FleetLineAim.h"
#include "AI/RivalOncomingYield.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;
using Phase = OncomingYieldPhase;
constexpr double Dt = 0.05;
constexpr PilotCommand Drive{0.73, -0.12, false, false};

void Check(bool condition, const char* message)
{
    if (!condition)
    {
        std::cerr << "RivalOncomingYield FAIL: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}
bool Same(PilotCommand a, PilotCommand b)
{
    return a.Throttle == b.Throttle && a.Steering == b.Steering &&
        a.Brake == b.Brake && a.Arrived == b.Arrived;
}

struct Encounter final
{
    int Gate = 0;
    std::uint64_t Frame = 55;
    std::uint64_t Actor = 47;
    std::uint64_t RivalPlacement = 11;
    std::uint64_t PlayerPlacement = 8;
    double RivalAlong = -4550.0;
    double PlayerAlong = -1950.0;
    double RivalSide = 0.0;
    double PlayerSide = 0.0;
    double RivalPace = 650.0;
    double PlayerPace = -750.0;
    double RivalLateral = 0.0;
    double PlayerLateral = 0.0;
    double HeadingOffset = 180.0;
    bool Simulation = true;
    bool Grounded = true;
    bool Priority = false;

    RivalOncomingYieldSample Next()
    {
        RivalAlong += RivalPace * Dt;
        PlayerAlong += PlayerPace * Dt;
        RivalSide += RivalLateral * Dt;
        PlayerSide += PlayerLateral * Dt;
        const auto road = DescribeFleetIncomingStraight(Gate);
        return {{Gate, {FleetLaneWorld(road, RivalAlong, RivalSide), road.Heading},
            {FleetLaneWorld(road, PlayerAlong, PlayerSide), road.Heading + HeadingOffset},
            {road.Forward.X * RivalPace + road.Right.X * RivalLateral,
             road.Forward.Y * RivalPace + road.Right.Y * RivalLateral},
            {road.Forward.X * PlayerPace + road.Right.X * PlayerLateral,
             road.Forward.Y * PlayerPace + road.Right.Y * PlayerLateral},
            Dt, 950.0, Actor, Frame + 1, Simulation, true, false},
            ++Frame, RivalPlacement, PlayerPlacement, Grounded, Priority};
    }
};

RivalOncomingYieldDecision Establish(RivalOncomingYield& model, Encounter& s)
{
    RivalOncomingYieldDecision decision;
    for (int i = 0; i < 6; ++i)
    {
        decision = model.Apply(Drive, s.Next());
        if (decision.Phase == Phase::Guiding)
        {
            Check(i >= 3, "initial baseline and candidate dwell before any optional steer");
            Check(std::abs(decision.LaneCm) == OncomingLaneOffsetCm &&
                  decision.Command.Throttle < Drive.Throttle && !decision.Command.Brake,
                "real early opponent permits only a bounded alternative");
            return decision;
        }
        Check(Same(decision.Command, Drive), "unconfirmed traffic cannot provide steering authority");
    }
    Check(false, "mounted early alternate should be possible on real long straight");
    return decision;
}
} // namespace

int main()
{
    using namespace latebrake;
    for (const int gate : {0, 2})
    {
        Encounter scene;
        scene.Gate = gate;
        const auto input = scene.Next();
        const auto pair = DescribeOncomingRoadPair(input.Motion);
        Check(pair.Available && pair.Opposing && pair.PredictedConflict &&
              pair.FirstContactSeconds > 0.69,
              "actual same-slab opposing velocity projects early contact on opposing authored orientations");
        const auto center = ScreenOncomingCorridor(input.Motion, 0.0);
        Check(center.Status == OncomingCorridorStatus::ProjectedActorContact,
              "centerline plan intersects the real ongoing player motion");
        const auto preferred = ChooseOncomingCorridor(input.Motion, pair);
        Check(preferred.Available() && preferred.LaneCm > 0.0,
              "a stable right-relative tie on symmetric physical corridors");

        RivalOncomingYield model;
        const auto chosen = Establish(model, scene);
        scene.RivalLateral = std::copysign(540.0, chosen.LaneCm);
        auto view = chosen;
        for (int i = 0; i < 16; ++i)
        {
            view = model.Apply(Drive, scene.Next());
            Check(view.Phase == Phase::Guiding && view.LaneCm == chosen.LaneCm,
                  "actual progress supports the same committed lane, no side flipping");
        }
        scene.RivalLateral = 0.0;
        for (int i = 0; i < 42 && view.Phase != Phase::Returning; ++i)
            view = model.Apply(Drive, scene.Next());
        Check(view.Phase == Phase::Returning && std::abs(view.LaneCm) < std::abs(chosen.LaneCm),
              "verified continuing past the player permits a rate-limited return");
        const PilotCommand emergency{0.0, -0.53, true, false};
        const auto out = model.Apply(emergency, scene.Next());
        Check(Same(out.Command, emergency) && !model.OwnsLane(),
              "a real previous emergency immediately wins over optional steering");
    }

    {
        Encounter scene;
        scene.PlayerSide = 10.0;
        scene.PlayerLateral = 170.0;
        const auto input = scene.Next();
        const auto pair = DescribeOncomingRoadPair(input.Motion);
        Check(pair.Opposing && pair.PredictedConflict, "player moving across the center projected gap");
        const auto safe = ChooseOncomingCorridor(input.Motion, pair);
        Check(safe.Available() && safe.LaneCm < 0.0,
            "choose the opposite side from measured player drift, not a fixed grid side");
    }
    {
        Encounter scene;
        RivalOncomingYield model;
        scene.PlayerPace = 350.0;
        for (int i = 0; i < 10; ++i)
            Check(Same(model.Apply(Drive, scene.Next()).Command, Drive),
                   "opposite-looking chassis moving in the same direction is not an oncoming rival");
        scene.Gate = 1;
        scene.RivalAlong = -2500.0;
        scene.PlayerAlong = -1350.0;
        scene.PlayerPace = -650.0;
        Check(!DescribeOncomingRoadPair(scene.Next().Motion).Available,
              "no hypothetical escape lanes on the two shorter connector slabs");
    }
    {
        Encounter scene;
        RivalOncomingYield model;
        Establish(model, scene);
        auto held = model.Apply(Drive, scene.Next());
        for (int i = 0; i < 15; ++i)
            held = model.Apply(Drive, scene.Next());
        Check(held.Phase == Phase::Waiting && held.Command.Throttle == 0.0 &&
              held.Command.Steering == 0.0 && !held.Command.Brake,
              "without actual progress stop optional steering; no fabricated brake");
        auto duplicate = scene.Next();
        --duplicate.WorldFrame;
        Check(Same(model.Apply(Drive, duplicate).Command, Drive) && !model.OwnsLane(),
              "stale frame removes optional steering or power influence immediately");
        scene.Grounded = false;
        Check(Same(model.Apply(Drive, scene.Next()).Command, Drive),
              "missing grounded pair cannot advertise a safe corridor");
        scene.Simulation = false;
        Check(model.Apply(Drive, scene.Next()).Phase == Phase::Legacy,
              "Arcade is a field-for-field pass-through");
    }
    {
        Encounter scene;
        RivalOncomingYield model;
        Establish(model, scene);
        ++scene.PlayerPlacement;
        Check(Same(model.Apply(Drive, scene.Next()).Command, Drive) && !model.OwnsLane(),
              "new physical placement does not reuse either chosen side or traffic dwell");
        scene.Priority = true;
        Check(Same(model.Apply(Drive, scene.Next()).Command, Drive),
              "older race logic may own the frame completely");
    }
    {
        Encounter scene;
        scene.PlayerAlong = scene.RivalAlong + 525.0;
        const auto immediate = scene.Next();
        Check(ScreenOncomingCorridor(immediate.Motion, OncomingLaneOffsetCm).Status ==
              OncomingCorridorStatus::ProjectedActorContact,
              "immediate body overlap may not become an optional lane-change proposal");
        auto invalid = immediate;
        invalid.Motion.RivalVelocity.X = std::numeric_limits<double>::quiet_NaN();
        Check(!DescribeOncomingRoadPair(invalid.Motion).Available,
              "invalid velocity never yields inferred roadspace");
    }
    return EXIT_SUCCESS;
}
