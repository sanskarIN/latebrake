#include "AI/FleetLineAim.h"
#include "AI/RivalRearCourtesy.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <numbers>

namespace
{
using namespace latebrake;
using Phase = RivalRearCourtesyPhase;
const PilotCommand Drive{0.72, 0.08, false, false};

void Check(bool value, const char* caseName)
{
    if (!value)
    {
        std::cerr << "RivalRearCourtesy FAIL: " << caseName << '\n';
        std::exit(EXIT_FAILURE);
    }
}
void Unchanged(PilotCommand output, PilotCommand original, const char* caseName)
{
    Check(output.Throttle == original.Throttle && output.Steering == original.Steering &&
        output.Brake == original.Brake && output.Arrived == original.Arrived, caseName);
}
RivalRearCourtesySample Sample(int gate, double rear = -2000.0, double rivalSide = 0.0,
    double playerSide = 0.0, double difference = 550.0, double playerAcross = 0.0,
    double rivalAlong = -3900.0)
{
    const auto road = DescribeFleetIncomingStraight(gate);
    const double speed = 1500.0;
    return {{0.06, gate, FleetLaneWorld(road, rivalAlong, rivalSide),
              FleetLaneWorld(road, rivalAlong + rear, playerSide),
              road.Heading * std::numbers::pi / 180.0,
              road.Forward.X * speed, road.Forward.Y * speed,
              road.Forward.X * (speed + difference) + road.Right.X * playerAcross,
              road.Forward.Y * (speed + difference) + road.Right.Y * playerAcross,
              true, true}, 17, 2, road.Heading, true, true, true, false};
}
RivalRearCourtesyDecision Engage(RivalRearCourtesy& model, int gate)
{
    const auto sample = Sample(gate);
    for (int i = 0; i < 4; ++i)
    {
        const auto qualify = model.Apply(Drive, sample);
        Check(!model.OwnsLane(), "identity baseline plus dwell before steering");
        Unchanged(qualify.Command, Drive, "no courtesy outputs until qualified");
    }
    const auto committed = model.Apply(Drive, sample);
    Check(committed.Phase == Phase::Holding && committed.LaneTargetCm > 0.0,
        "faster centered player behind selects a single authored lane");
    Check(committed.Command.Throttle < Drive.Throttle &&
          std::abs(committed.Command.Steering) <= 0.38 && !committed.Command.Brake,
        "holding only caps throttle and applies bounded steering");
    return committed;
}
}

int main()
{
    // Opposite long authored directions must not flip road-relative logic.
    for (const int gate : {0, 2})
    {
        RivalRearCourtesy model;
        const auto committed = Engage(model, gate);
        const double lane = committed.LaneTargetCm;
        const auto alongside = Sample(gate, 0.0, lane, 0.0);
        for (int i = 0; i < 8; ++i)
        {
            const auto observed = model.Apply(Drive, alongside);
            Check(observed.Phase == Phase::Holding && observed.LaneTargetCm == lane,
                "side-by-side is not clearance even across several samples");
        }
        auto ahead = Sample(gate, 1400.0, lane, 0.0, 250.0);
        for (int i = 0; i < 3; ++i)
            Check(model.Apply(Drive, ahead).Phase == Phase::Holding,
                "a moment of measured lead is not enough");
        auto returned = model.Apply(Drive, ahead);
        Check(returned.Phase == Phase::Returning && returned.LaneTargetCm == 0.0,
            "sustained safe player lead permits returning to the original line");
        returned = model.Apply(Drive, Sample(gate, 400.0, 210.0, 0.0, -350.0));
        Check(returned.Phase == Phase::WaitingForClearance &&
              returned.Command.Brake && returned.Command.Steering == 0.0,
              "lost clearance during merge must stop rather than dart across");
        for (int i = 0; i < 3; ++i)
            Check(model.Apply(Drive, ahead).Phase == Phase::WaitingForClearance,
                "return reacquires dwell after conflict");
        Check(model.Apply(Drive, ahead).Phase == Phase::Returning,
            "verified clearance resumes return");
        ahead = Sample(gate, 1500.0, 30.0, 0.0, 100.0);
        const auto clear = model.Apply(Drive, ahead);
        Check(clear.Phase == Phase::Retired && !model.OwnsLane(),
            "measured near-center lateral recovery retires the lane on the real gate");
        Unchanged(clear.Command, Drive, "after retirement only upstream command runs");
        for (int i = 0; i < 10; ++i)
            Check(model.Apply(Drive, Sample(gate)).Phase == Phase::Retired,
                "no repeated move on the same gate");
    }

    for (const auto& blocked : {
        Sample(0, -2000.0, 0.0, 0.0, -250.0), // no faster car
        Sample(0, -2000.0, 0.0, 360.0),       // already passing in another lane
        Sample(0, -1500.0, 0.0, 0.0, 1100.0), // predicted conflict in swept approach
        Sample(0, -2000.0, 0.0, 0.0, 550.0, 0.0, -2900.0), // corner
        Sample(1, -2000.0, 0.0, 0.0, 550.0, 0.0, -2700.0)  // short side
    })
    {
        RivalRearCourtesy model;
        for (int i = 0; i < 9; ++i)
            Unchanged(model.Apply(Drive, blocked).Command, Drive,
                "no courtesy on a wrong or unsafe approach");
    }

    RivalRearCourtesy backwardsPlayer;
    auto backwards = Sample(0);
    backwards.PlayerHeadingDegrees = 180.0;
    for (int i = 0; i < 10; ++i)
        Unchanged(backwardsPlayer.Apply(Drive, backwards).Command, Drive,
            "projected rear approach cannot use a wrong-way player footprint");

    RivalRearCourtesy model;
    Engage(model, 0);
    auto stale = Sample(0, 0.0, 440.0);
    stale.FreshTraffic = false;
    const auto unobserved = model.Apply(Drive, stale);
    Check(unobserved.Phase == Phase::WaitingForClearance && unobserved.Command.Brake,
        "stale tracked car while committed is not merge permission");
    stale.FreshTraffic = true;
    stale.PlayerPlacement++;
    Check(model.Apply(Drive, stale).Command.Brake,
        "changed placement is not proof of trailing clearance");
    stale.HigherPriorityManeuver = true;
    Unchanged(model.Apply(Drive, stale).Command, Drive, "real maneuver owner overrides courtesy");
    const PilotCommand Brake{0.0, -0.16, true, false};
    Unchanged(model.Apply(Brake, stale).Command, Brake, "authoritative brake remains exact");
    stale.Simulation = false;
    Unchanged(model.Apply(Drive, stale).Command, Drive, "Arcade remains byte-for-field neutral");
    Check(!model.OwnsLane(), "Arcade clears old courtesy memory");

    model.Reset();
    Engage(model, 0);
    const auto along = Sample(0, 0.0, 440.0);
    RivalRearCourtesyDecision waited;
    for (int i = 0; i < 64; ++i)
        waited = model.Apply(Drive, along);
    Check(waited.Phase == Phase::WaitingForClearance && waited.Command.Brake,
        "movement budget expires into cautious no-merge if still side by side");
    const auto nextGate = model.Apply(Drive, Sample(2));
    Check(!model.OwnsLane() && nextGate.Phase == Phase::Idle,
        "verified next gate discards the old lane before acquiring another");
    return EXIT_SUCCESS;
}
