#include "AI/FleetLineAim.h"
#include "AI/RivalPitBerthPassReservation.h"
#include "Racing/RacePitService.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;

constexpr double Dt = 0.05;
constexpr PilotCommand Route{0.75, -0.21, false, false};
constexpr PilotCommand Pass{0.60, 0.32, false, false};
constexpr int SouthGate = 0;

void Check(bool passed, const char* description)
{
    if (!passed)
    {
        std::cerr << "RivalPitBerthPassReservation FAIL: " << description << '\n';
        std::exit(EXIT_FAILURE);
    }
}

bool Same(PilotCommand a, PilotCommand b) noexcept
{
    return a.Throttle == b.Throttle && a.Steering == b.Steering && a.Brake == b.Brake &&
        a.Arrived == b.Arrived;
}

bool Same(RivalPassOutput a, RivalPassOutput b) noexcept
{
    return Same(a.Command, b.Command) && a.Passing == b.Passing &&
        a.TargetLaneOffsetCm == b.TargetLaneOffsetCm;
}

RivalPitBerthFrame Sample(CircuitPoint player = RacePitBay, CircuitPoint movement = {}) noexcept
{
    RivalPitBerthFrame frame{};
    frame.WorldFrame = 1;
    frame.RivalPlacement = 8;
    frame.PlayerPlacement = 12;
    frame.MeasuredPavedPair = true;
    frame.Motion.NextGate = SouthGate;
    frame.Motion.Rival = {{-1420.0, SouthY}, 0.0};
    frame.Motion.Leader = {player, 0.0};
    frame.Motion.RivalVelocity = {1700.0, 0.0};
    frame.Motion.LeaderVelocity = movement;
    frame.Motion.FrameSeconds = Dt;
    frame.Motion.SafeDeceleration = 600.0;
    frame.Motion.ActorKey = 91;
    frame.Motion.Sequence = 1;
    frame.Motion.Simulation = true;
    frame.Motion.Qualified = true;
    return frame;
}

RivalPassOutput Proposal(double laneOffset = RacePitBay.Y - SouthY) noexcept
{
    return {Pass, true, laneOffset};
}

void Advance(RivalPitBerthFrame& frame, CircuitPoint nextLeaderVelocity) noexcept
{
    auto& motion = frame.Motion;
    motion.Rival.Position.X += motion.RivalVelocity.X * Dt;
    motion.Rival.Position.Y += motion.RivalVelocity.Y * Dt;
    motion.Leader.Position.X +=
        (motion.LeaderVelocity.X + nextLeaderVelocity.X) * (Dt * 0.5);
    motion.Leader.Position.Y +=
        (motion.LeaderVelocity.Y + nextLeaderVelocity.Y) * (Dt * 0.5);
    motion.LeaderVelocity = nextLeaderVelocity;
    ++frame.WorldFrame;
    ++motion.Sequence;
}

void Advance(RivalPitBerthFrame& frame) noexcept
{
    Advance(frame, frame.Motion.LeaderVelocity);
}

RivalPitBerthPassDecision Arm(RivalPitBerthPassReservation& pass, RivalPitBerthFrame& frame)
{
    for (int i = 0; i < 3; ++i)
    {
        const auto probed = pass.Apply(Route, Proposal(), frame, false);
        Check(probed.Observation.Phase == PitBerthPhase::ObservingIngress &&
            probed.Directive == PitBerthPassDirective::Unmodified &&
            Same(probed.Output, Proposal()), "seed and short dwell do not reserve the bay");
        Advance(frame);
    }
    auto decision = pass.Apply(Route, Proposal(), frame, false);
    Check(decision.Observation.Phase == PitBerthPhase::Parked &&
        decision.Observation.ReservesBerth(), "measured parked dwell established the reservation");
    return decision;
}

void TestMeasuredIngressAndDifferentLane()
{
    RivalPitBerthPassReservation pass;
    auto frame = Sample({-140.0, SouthY}, {180.0, 510.0});
    for (int i = 0; i < 2; ++i)
    {
        const auto early = pass.Apply(Route, Proposal(), frame, false);
        Check(early.Directive == PitBerthPassDirective::Unmodified &&
            !early.Observation.ReservesBerth(), "one coherent ingress tick is too little");
        Advance(frame);
    }
    const auto incoming = pass.Apply(Route, Proposal(), frame, false);
    Check(incoming.Observation.Phase == PitBerthPhase::Incoming &&
        incoming.Directive == PitBerthPassDirective::DeclineNew,
        "contiguous measured trajectory into the berth vetoes a crossing new pass");
    Check(!incoming.Output.Passing && incoming.Output.TargetLaneOffsetCm == 0.0 &&
        incoming.Output.Command.Throttle == Pass.Throttle &&
        incoming.Output.Command.Steering == Route.Steering &&
        !incoming.Output.Command.Brake && !incoming.Output.Command.Arrived,
        "decline preserves the conservative route and adds no brake or result");
    Advance(frame);
    const auto opposite = Proposal(-400.0);
    const auto free = pass.Apply(Route, opposite, frame, false);
    Check(free.Observation.ReservesBerth() && free.Directive == PitBerthPassDirective::Unmodified &&
        Same(free.Output, opposite), "a lane separated from the same reserved berth stays available");

    pass.Reset();
    auto tangent = Sample({-600.0, SouthY}, {560.0, 0.0});
    for (int i = 0; i < 5; ++i)
    {
        const auto reading = pass.Apply(Route, Proposal(), tangent, false);
        Check(!reading.Observation.ReservesBerth() && Same(reading.Output, Proposal()),
            "motion parallel to the bay axis must not masquerade as entry");
        Advance(tangent);
    }
}

void TestCommittedHoldAndMeasuredCenterReturn()
{
    RivalPitBerthPassReservation pass;
    auto frame = Sample();
    Check(Arm(pass, frame).Directive == PitBerthPassDirective::DeclineNew,
        "parked berth vetoes a new pass on its own lane");
    for (int i = 0; i < 3; ++i)
    {
        Advance(frame);
        const auto hold = pass.Apply(Route, Proposal(), frame, true);
        Check(hold.Directive == PitBerthPassDirective::HoldCommitted && hold.Output.Passing &&
            hold.Output.TargetLaneOffsetCm == Proposal().TargetLaneOffsetCm &&
            hold.Output.Command.Throttle == 0.0 && hold.Output.Command.Steering == 0.0 &&
            !hold.Output.Command.Brake && !hold.Output.Command.Arrived,
            "positive clearance timer must hold identity and zero optional axes before handback");
    }
    Advance(frame);
    const auto returned = pass.Apply(Route, Proposal(), frame, true);
    Check(returned.Directive == PitBerthPassDirective::ReturnToCenter && !returned.Output.Passing &&
        returned.Output.TargetLaneOffsetCm == 0.0 &&
        std::abs(returned.Output.Command.Steering) <= 0.36 &&
        returned.Output.Command.Throttle == Pass.Throttle &&
        !returned.Output.Command.Brake && !returned.Output.Command.Arrived,
        "consecutive measured clear center permits bounded return with no new brake or result");
}

void TestRevocationsAndPriority()
{
    for (int reason = 0; reason < 7; ++reason)
    {
        RivalPitBerthPassReservation pass;
        auto frame = Sample();
        Arm(pass, frame);
        Advance(frame);
        auto expected = PitBerthPhase::Unavailable;
        switch (reason)
        {
        case 0: --frame.WorldFrame; break;
        case 1: ++frame.WorldFrame; expected = PitBerthPhase::ObservingIngress; break;
        case 2: ++frame.PlayerPlacement; expected = PitBerthPhase::ObservingIngress; break;
        case 3: ++frame.Motion.ActorKey; expected = PitBerthPhase::ObservingIngress; break;
        case 4: frame.MeasuredPavedPair = false; break;
        case 5: frame.Motion.Simulation = false; expected = PitBerthPhase::Legacy; break;
        case 6: frame.Motion.FrameSeconds = std::numeric_limits<double>::quiet_NaN(); break;
        default: std::exit(EXIT_FAILURE);
        }
        const auto revoked = pass.Apply(Route, Proposal(), frame, true);
        Check(revoked.Observation.Phase == expected &&
            revoked.Directive == PitBerthPassDirective::Unmodified &&
            Same(revoked.Output, Proposal()), "stale, incompatible, Arcade or invalid evidence revokes immediately");
    }
    RivalPitBerthPassReservation pass;
    auto frame = Sample();
    Arm(pass, frame);
    Advance(frame);
    auto brake = Proposal();
    brake.Command.Brake = true;
    const auto held = pass.Apply(Route, brake, frame, true);
    Check(held.Observation.ReservesBerth() &&
        held.Directive == PitBerthPassDirective::Unmodified && Same(held.Output, brake),
        "a real existing brake is never neutralized by berth logic");
}

void TestReleaseDistinguishesShortExitFromMeasuredClear()
{
    RivalPitBerthEvidence evidence;
    auto frame = Sample({RacePitBay.X, RacePitBay.Y - 195.0});
    for (int i = 0; i < 3; ++i)
    {
        Check(evidence.Observe(frame).Phase == PitBerthPhase::ObservingIngress,
            "initial occupied surface needs contiguous measurement");
        Advance(frame);
    }
    Check(evidence.Observe(frame).Phase == PitBerthPhase::Parked, "stopped at inner edge is parked");
    Advance(frame, {0.0, -1000.0});
    Check(evidence.Observe(frame).Phase == PitBerthPhase::Clearing, "moving away starts clearing");
    while ((RacePitBay.Y - frame.Motion.Leader.Position.Y) < 430.0)
    {
        Advance(frame);
        Check(evidence.Observe(frame).Phase == PitBerthPhase::Clearing,
            "crossing release distance alone cannot immediately clear the reservation");
    }
    for (int i = 0; i < 2; ++i)
    {
        Advance(frame);
        Check(evidence.Observe(frame).ReservesBerth(), "short measured departure still reserves");
    }
    Advance(frame);
    Check(evidence.Observe(frame).Phase == PitBerthPhase::Clear,
        "continuous measured travel beyond the bay releases the reservation");
}
} // namespace

int main()
{
    TestMeasuredIngressAndDifferentLane();
    TestCommittedHoldAndMeasuredCenterReturn();
    TestRevocationsAndPriority();
    TestReleaseDistinguishesShortExitFromMeasuredClear();
    std::cout << "RivalPitBerthPassReservation: 4 scenarios passed\n";
    return EXIT_SUCCESS;
}
