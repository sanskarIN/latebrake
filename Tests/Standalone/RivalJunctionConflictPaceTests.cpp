#include "AI/FleetLineAim.h"
#include "AI/RivalJunctionConflictPace.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;
using Phase = JunctionConflictPhase;
constexpr double Frame = 0.05;
constexpr PilotCommand Drive{0.76, -0.22, false, false};

void Check(bool condition, const char* name)
{
    if (!condition)
    {
        std::cerr << "RivalJunctionConflictPace FAIL: " << name << '\n';
        std::exit(EXIT_FAILURE);
    }
}
bool Same(PilotCommand a, PilotCommand b)
{
    return a.Throttle == b.Throttle && a.Steering == b.Steering &&
        a.Brake == b.Brake && a.Arrived == b.Arrived;
}
struct Scene final
{
    int Gate = 0;
    std::uint64_t Sequence = 0;
    std::uint64_t Actor = 35;
    std::uint64_t Placement = 8;
    double RivalAlong = -1600.0;
    double RivalSpeed = 1100.0;
    double PlayerOutward = 1550.0;
    double PlayerVelocity = -1200.0;
    double PlayerLateral = 0.0;
    double PlayerHeadingOffset = 180.0;
    double BrakeForecast = 620.0;
    bool Simulation = true;
    bool Grounded = true;
    bool Priority = false;
    bool Passing = false;

    RivalJunctionConflictSample Next()
    {
        const auto incoming = DescribeFleetIncomingStraight(Gate);
        const auto outgoing = DescribeFleetIncomingStraight((Gate + 1) % CircuitGateCount);
        RivalAlong += RivalSpeed * Frame;
        PlayerOutward += PlayerVelocity * Frame;
        const auto player = CircuitPoint{
            incoming.Gate.X + outgoing.Forward.X * PlayerOutward +
                outgoing.Right.X * PlayerLateral,
            incoming.Gate.Y + outgoing.Forward.Y * PlayerOutward +
                outgoing.Right.Y * PlayerLateral};
        return {{Gate, {FleetLaneWorld(incoming, RivalAlong, 0.0), incoming.Heading},
            {player, outgoing.Heading + PlayerHeadingOffset},
            {incoming.Forward.X * RivalSpeed, incoming.Forward.Y * RivalSpeed},
            {outgoing.Forward.X * PlayerVelocity, outgoing.Forward.Y * PlayerVelocity},
            Frame, BrakeForecast, Actor, ++Sequence, Simulation, true, Passing},
            Placement, Grounded, Priority};
    }
};

RivalJunctionConflictDecision Qualify(RivalJunctionConflictPace& model, Scene& scene)
{
    for (int sample = 0; sample < 2; ++sample)
    {
        const auto pending = model.Apply(Drive, scene.Next());
        Check(pending.Phase == Phase::Observing && Same(pending.Command, Drive),
            "prediction must follow coherent observed motion and entry dwell");
    }
    const auto measured = model.Apply(Drive, scene.Next());
    Check(measured.Phase == Phase::SoftYield && measured.FirstConflictSeconds > 0.40 &&
          measured.FirstConflictSeconds <= RivalJunctionConflictPace::ForecastSeconds,
        "cross-branch prediction at all authored pivots looks beyond near emergency");
    Check(measured.Command.Throttle < Drive.Throttle &&
          measured.Command.Steering == Drive.Steering &&
          measured.Command.Brake == Drive.Brake && !measured.Command.Arrived,
        "advisory removes propulsion only, never earlier emergency authority");
    return measured;
}
}

int main()
{
    using namespace latebrake;
    for (int gate = 0; gate < CircuitGateCount; ++gate)
    {
        RivalJunctionConflictPace model;
        Scene scene;
        scene.Gate = gate;
        scene.PlayerHeadingOffset = gate % 2 ? 0.0 : 180.0;
        const auto capped = Qualify(model, scene);
        const PilotCommand prior{0.03, 0.55, false, false};
        Check(Same(model.Apply(prior, scene.Next()).Command, prior),
            "does not increase smaller throttle or overwrite another steering controller");

        scene.PlayerVelocity = 0.0;
        auto clear = model.Apply(Drive, scene.Next());
        Check(clear.Phase == Phase::ClearDwell && clear.ThrottleCeiling <= capped.ThrottleCeiling,
            "a single open-looking frame cannot release earlier measured conflict");
        for (int i = 0; i < 3; ++i)
            clear = model.Apply(Drive, scene.Next());
        Check(clear.Phase == Phase::Handback && clear.ThrottleCeiling > capped.ThrottleCeiling,
            "a coherent clear corridor gradually restores optional pace");
    }

    {
        RivalJunctionConflictPace model;
        Scene scene;
        scene.RivalAlong = -1050.0;
        scene.PlayerOutward = 450.0;
        scene.PlayerVelocity = -400.0;
        RivalJunctionConflictDecision close;
        for (int i = 0; i < 3; ++i)
            close = model.Apply(Drive, scene.Next());
        Check(close.Phase == Phase::SoftYield, "observed inward branch arrival near the pivot");
        scene.PlayerVelocity = 0.0;
        close = model.Apply(Drive, scene.Next());
        Check(close.Phase == Phase::SoftYield,
            "stopping inside the predicted overlap does not clear a prior threat");
    }

    for (const bool movingAway : {true, false})
    {
        RivalJunctionConflictPace model;
        Scene scene;
        scene.PlayerVelocity = movingAway ? 1000.0 : -390.0;
        scene.PlayerOutward = 2050.0;
        for (int i = 0; i < 5; ++i)
        {
            const auto out = model.Apply(Drive, scene.Next());
            Check(Same(out.Command, Drive),
                "departure or separated arrivals must not trigger caution");
        }
    }
    {
        RivalJunctionConflictPace model;
        Scene invalid;
        invalid.PlayerLateral = 1300.0;
        for (int i = 0; i < 5; ++i)
            Check(Same(model.Apply(Drive, invalid.Next()).Command, Drive),
                "crossing a mathematical line outside the authored slab is no policy input");
    }
    {
        RivalJunctionConflictPace model;
        Scene scene;
        Qualify(model, scene);
        auto duplicate = scene.Next();
        duplicate.Motion.Sequence--;
        Check(model.Apply(Drive, duplicate).Phase == Phase::Unavailable,
            "duplicates discard optional hold and preserve sequence authority");
        Check(Same(model.Apply(Drive, scene.Next()).Command, Drive),
            "a gap cannot reuse dwell from an older frame");
        scene.Grounded = false;
        Check(Same(model.Apply(Drive, scene.Next()).Command, Drive),
            "lost physical support withdraws optional policy");
        scene.Grounded = true;
        scene.BrakeForecast = std::numeric_limits<double>::quiet_NaN();
        Check(model.Apply(Drive, scene.Next()).Phase == Phase::Unavailable,
            "unknown brake forecast does not expose speculative advice");
    }
    {
        RivalJunctionConflictPace model;
        Scene scene;
        Qualify(model, scene);
        const auto emergency = PilotCommand{0.0, 0.42, true, false};
        Check(Same(model.Apply(emergency, scene.Next()).Command, emergency),
            "upstream real brake and steering are exactly preserved");
        ++scene.Placement;
        Check(model.Apply(Drive, scene.Next()).Phase == Phase::Observing,
            "new placement starts an independent continuity baseline");
        scene.Priority = true;
        Check(Same(model.Apply(Drive, scene.Next()).Command, Drive),
            "verified route/return/edge authority wins");
        scene.Priority = false;
        scene.Simulation = false;
        const auto legacy = model.Apply(Drive, scene.Next());
        Check(legacy.Phase == Phase::Legacy && Same(legacy.Command, Drive),
            "Arcade ignores every forecast, even one close to conflict");
    }
    return EXIT_SUCCESS;
}
