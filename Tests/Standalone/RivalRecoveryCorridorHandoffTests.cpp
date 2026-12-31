#include "AI/FleetLineAim.h"
#include "AI/RivalRecoveryCorridorHandoff.h"

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace
{
using namespace latebrake;
using Phase = RecoveryCorridorPhase;
constexpr double Frame = 0.05;
constexpr PilotCommand Drive{0.76, 0.68, false, false};
constexpr PilotCommand Brake{0.0, -0.52, true, false};

void Check(bool condition, const char* failure)
{
    if (!condition)
    {
        std::cerr << "RivalRecoveryCorridorHandoff FAIL: " << failure << '\n';
        std::exit(EXIT_FAILURE);
    }
}
bool Same(PilotCommand a, PilotCommand b)
{
    return a.Throttle == b.Throttle && a.Steering == b.Steering &&
        a.Brake == b.Brake && a.Arrived == b.Arrived;
}

struct PhysicalPair final
{
    int Gate = 1;
    std::uint64_t FrameId = 40;
    std::uint64_t RivalPlacement = 7;
    std::uint64_t Player = 24;
    std::uint64_t PlayerPlacement = 12;
    bool Simulation = true;
    bool Grounded = true;
    bool Fresh = true;
    bool Priority = false;
    double RivalSide = 0.0;
    double PlayerSide = 0.0;
    double RivalStation = 0.0;
    double PlayerStation = 0.0;
    double RivalForwardSpeed = 0.0;
    double PlayerForwardSpeed = 0.0;
    double RivalSideSpeed = 0.0;
    double PlayerSideSpeed = 0.0;

    explicit PhysicalPair(int gate = 1) : Gate(gate)
    {
        const auto road = DescribeFleetIncomingStraight(gate);
        RivalStation = PlayerStation = FleetLaneAlong(road, RivalRecovery(gate).Position);
    }

    SingleRivalRecoverySelection Select() const
    {
        return SelectSingleRivalRecovery(Gate, {true, HumanGridSlot, Player,
                                               RivalRecovery(Gate), 0.0, 0.0});
    }

    void Begin(RivalRecoveryCorridorHandoff& policy)
    {
        const auto chosen = Select();
        Check(chosen.Status == SingleRivalRecoveryStatus::LateralClear,
              "test starts with the actual occupancy-approved alternate");
        const auto road = DescribeFleetIncomingStraight(Gate);
        RivalSide = FleetLaneLateral(road, chosen.Pose.Position);
        policy.OnVerifiedLateralPlacement(Gate, chosen, true, FrameId,
            RivalPlacement, Player, PlayerPlacement);
        Check(policy.OwnsPlacement(), "live verified alternate arms corridor only");
    }

    RivalRecoveryCorridorSample Next()
    {
        const auto road = DescribeFleetIncomingStraight(Gate);
        RivalStation += RivalForwardSpeed * Frame;
        PlayerStation += PlayerForwardSpeed * Frame;
        RivalSide += RivalSideSpeed * Frame;
        PlayerSide += PlayerSideSpeed * Frame;
        const auto rivalry = FleetLaneWorld(road, RivalStation, RivalSide);
        const auto human = FleetLaneWorld(road, PlayerStation, PlayerSide);
        const CircuitPoint rivalVelocity{road.Forward.X * RivalForwardSpeed + road.Right.X * RivalSideSpeed,
            road.Forward.Y * RivalForwardSpeed + road.Right.Y * RivalSideSpeed};
        const CircuitPoint playerVelocity{road.Forward.X * PlayerForwardSpeed + road.Right.X * PlayerSideSpeed,
            road.Forward.Y * PlayerForwardSpeed + road.Right.Y * PlayerSideSpeed};
        return {{Gate, {rivalry, road.Heading}, {human, road.Heading}, rivalVelocity, playerVelocity,
            Frame, 650.0, Player, FrameId + 1, Simulation, true, false},
            ++FrameId, RivalPlacement, PlayerPlacement, Grounded, Fresh, Priority};
    }
};
}

int main()
{
    using namespace latebrake;
    for (int gate : {1, 2})
    {
        RivalRecoveryCorridorHandoff model;
        PhysicalPair measured(gate);
        measured.Begin(model);
        const double original = measured.RivalSide;
        for (int i = 0; i < 4; ++i)
        {
            const auto held = model.Apply(Drive, measured.Next());
            Check(held.Phase == Phase::Holding && held.TargetLaneCm == original &&
                  std::abs(held.Command.Steering) < 1.0e-8,
                "the alternate lane stays measured while the real blocking player still sits at center");
            Check(held.Command.Throttle <= Drive.Throttle && !held.Command.Brake,
                "bounded mild driving only; no extra throttle or new brake");
        }

        measured.PlayerForwardSpeed = 2350.0;
        RivalRecoveryCorridorDecision state{};
        for (int i = 0; i < 11 && state.Phase != Phase::Returning; ++i)
            state = model.Apply(Drive, measured.Next());
        Check(state.Phase == Phase::Returning && std::abs(state.TargetLaneCm) < std::abs(original) &&
              std::abs(state.TargetLaneCm) > 0.0,
              "fresh clearance first authorizes a partial bounded move, not a sudden full center snap");
        Check(std::abs(state.Command.Steering) <= RivalRecoveryCorridorHandoff::MaximumSteering,
              "existing downstream yaw safeguard receives a bounded request");

        const auto realBrake = model.Apply(Brake, measured.Next());
        Check(Same(realBrake.Command, Brake) && realBrake.Phase == Phase::BrakeAuthority,
              "earlier traffic or route brake remains exact and owns the frame");
        const auto afterBrake = model.Apply(Drive, measured.Next());
        Check(afterBrake.Phase == Phase::Holding &&
              std::abs(afterBrake.TargetLaneCm - measured.RivalSide) < 1.0e-8,
              "resuming after a brake requalifies center dwell from the actual body lane");
    }
    {
        RivalRecoveryCorridorHandoff model;
        PhysicalPair measured;
        const auto viable = measured.Select();
        model.OnVerifiedLateralPlacement(measured.Gate, viable, false, measured.FrameId,
            measured.RivalPlacement, measured.Player, measured.PlayerPlacement);
        Check(!model.OwnsPlacement(), "failed or unreported engine placement does not arm");
        auto wrong = viable;
        wrong.Status = SingleRivalRecoveryStatus::PrimaryClear;
        model.OnVerifiedLateralPlacement(measured.Gate, wrong, true, measured.FrameId,
            measured.RivalPlacement, measured.Player, measured.PlayerPlacement);
        Check(!model.OwnsPlacement(), "ordinary center placement uses old rejoin only");
        wrong = viable;
        wrong.Pose.Position.X += 200.0;
        model.OnVerifiedLateralPlacement(measured.Gate, wrong, true, measured.FrameId,
            measured.RivalPlacement, measured.Player, measured.PlayerPlacement);
        Check(!model.OwnsPlacement(), "reported offset must match exact authored axis and station");
    }
    {
        RivalRecoveryCorridorHandoff model;
        PhysicalPair measured;
        measured.Begin(model);
        measured.Grounded = false;
        const auto first = model.Apply(Drive, measured.Next());
        Check(first.Phase == Phase::Reacquiring && first.Command.Throttle == 0.0 &&
              first.Command.Steering == 0.0 && !first.Command.Brake,
              "unconfirmed first contact can only wait with neutral controls");
        measured.Grounded = true;
        Check(model.Apply(Drive, measured.Next()).Phase == Phase::Holding,
              "actual fresh contact opens the approved corridor");

        measured.PlayerSideSpeed = std::copysign(640.0, measured.RivalSide);
        const auto lost = model.Apply(Drive, measured.Next());
        Check(lost.Phase == Phase::WaitingForClearance && lost.Command.Steering == 0.0 &&
              lost.Command.Throttle == 0.0 && !lost.Command.Brake,
              "measured sweep toward held lane does not authorize another steer");
        auto repeated = measured.Next();
        --repeated.WorldFrame;
        Check(Same(model.Apply(Drive, repeated).Command, Drive) && !model.OwnsPlacement(),
              "stale callback retires only the optional provider");
    }
    {
        RivalRecoveryCorridorHandoff model;
        PhysicalPair measured;
        measured.Begin(model);
        ++measured.PlayerPlacement;
        Check(Same(model.Apply(Drive, measured.Next()).Command, Drive) &&
              !model.OwnsPlacement(), "a new player placement invalidates old traffic proof");

        measured.Begin(model);
        measured.RivalStation += 170.0;
        Check(Same(model.Apply(Drive, measured.Next()).Command, Drive) &&
              !model.OwnsPlacement(), "observed post-placement body is not at the approved corridor");
    }
    {
        RivalRecoveryCorridorHandoff model;
        PhysicalPair measured;
        measured.Begin(model);
        auto decision = model.Apply(Drive, measured.Next());
        Check(decision.Phase == Phase::Holding, "test has eligible alternate authority");
        for (int i = 0; i < 36; ++i)
            decision = model.Apply(Drive, measured.Next());
        Check(!model.OwnsPlacement() && Same(decision.Command, Drive),
            "the optional controller releases at a hard observation window");
        measured.Simulation = false;
        Check(model.Apply(Drive, measured.Next()).Phase == Phase::Legacy,
              "Arcade has no alternate behavior or placement memory");
    }
    return EXIT_SUCCESS;
}
