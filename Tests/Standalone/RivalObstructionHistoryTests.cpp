#include "AI/FleetLineAim.h"
#include "AI/RivalObstructionHistory.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;
using Phase = RivalObstructionPhase;
constexpr double Frame = 0.05;

void Require(bool condition, const char* name)
{
    if (!condition)
    {
        std::cerr << "RivalObstructionHistory FAIL: " << name << '\n';
        std::exit(EXIT_FAILURE);
    }
}

struct MeasuredTimeline
{
    int Gate = 0;
    std::uint64_t Sequence = 0;
    std::uint64_t Actor = 47;
    std::uint64_t Placement = 8;
    double RivalAlong = -2650.0;
    double LeaderAlong = -1470.0;
    double RivalSpeed = 0.0;
    double LeaderSpeed = 0.0;
    double PlayerSide = 0.0;
    double PlayerSidePace = 0.0;
    double PlayerHeadingDelta = 0.0;
    bool Simulation = true;
    bool Qualified = true;
    bool Passing = false;
    bool Fresh = true;
    bool TrafficBrake = false;

    RivalObstructionSample Next()
    {
        RivalAlong += RivalSpeed * Frame;
        LeaderAlong += LeaderSpeed * Frame;
        PlayerSide += PlayerSidePace * Frame;
        const auto road = DescribeFleetIncomingStraight(Gate);
        return {{Gate, {FleetLaneWorld(road, RivalAlong, 0.0), road.Heading},
            {FleetLaneWorld(road, LeaderAlong, PlayerSide), road.Heading + PlayerHeadingDelta},
            {road.Forward.X * RivalSpeed, road.Forward.Y * RivalSpeed},
            {road.Forward.X * LeaderSpeed + road.Right.X * PlayerSidePace,
             road.Forward.Y * LeaderSpeed + road.Right.Y * PlayerSidePace},
            Frame, 600.0, Actor, ++Sequence, Simulation, Qualified, Passing},
            Placement, Fresh, TrafficBrake};
    }

    bool Excludes(const RivalObstructionHistory& history) const
    {
        return history.ExcludesStallOrNewPass(Gate, Actor, Placement, Sequence);
    }
};

RivalObstructionDecision Feed(RivalObstructionHistory& model, MeasuredTimeline& s,
                              int frames)
{
    RivalObstructionDecision out{};
    for (int i = 0; i < frames; ++i)
        out = model.Observe(s.Next());
    return out;
}

void ExpectExact(PilotCommand actual, PilotCommand expected, const char* name)
{
    Require(actual.Throttle == expected.Throttle && actual.Steering == expected.Steering &&
            actual.Brake == expected.Brake && actual.Arrived == expected.Arrived, name);
}
} // namespace

int main()
{
    using namespace latebrake;
    const PilotCommand drive{0.80, -0.37, false, false};
    const PilotCommand brake{0.0, +0.41, true, false};
    const PilotCommand alreadyCapped{0.13, +0.28, false, false};

    for (int gate : {0, 1})
    {
        RivalObstructionHistory history;
        MeasuredTimeline s;
        s.Gate = gate;
        auto view = Feed(history, s, 8);
        Require(!s.Excludes(history) && view.Episodes == 1,
            "single transient obstruction is insufficient");
        ExpectExact(history.ApplyHandback(drive), drive,
            "monitoring cannot slow a live rival");
        view = Feed(history, s, 6);
        Require(view.Phase == Phase::Blocking && s.Excludes(history),
            "sustained slow real leader on the same authored straight");
        Require(!history.ExcludesStallOrNewPass(gate, s.Actor, s.Placement + 1, s.Sequence),
            "changed placement can't inherit timing or suppress a new pass");
        Require(!history.ExcludesStallOrNewPass(gate, s.Actor, s.Placement, s.Sequence + 1),
            "a past control interval cannot be labeled as a newer observation");

        s.LeaderSpeed = 800.0;
        view = Feed(history, s, 5);
        Require(view.Phase == Phase::ConfirmingClear && s.Excludes(history),
            "separation needs real contiguous confirmation, not one open sample");
        view = Feed(history, s, 4);
        Require(view.Phase == Phase::Releasing && !s.Excludes(history) &&
                view.RecoveryThrottleCeiling < 0.40,
            "clear geometry retires the block and starts slow throttle handback");
        const auto eased = history.ApplyHandback(drive);
        Require(eased.Throttle < drive.Throttle && eased.Steering == drive.Steering &&
                !eased.Brake && !eased.Arrived,
            "the only added command effect is a soft throttle ceiling");
        ExpectExact(history.ApplyHandback(brake), brake, "emergency remains authoritative");
        ExpectExact(history.ApplyHandback(alreadyCapped), alreadyCapped,
            "handback may never add throttle against another installed limiter");
        const double earlyCap = view.RecoveryThrottleCeiling;
        view = Feed(history, s, 6);
        Require(view.Phase == Phase::Releasing && view.RecoveryThrottleCeiling > earlyCap,
            "sustained measured clearance releases throttle progressively");
        view = Feed(history, s, 15);
        Require(view.Phase == Phase::Monitoring && !s.Excludes(history),
            "clear handback finishes on the same actual paved approach");
        ExpectExact(history.ApplyHandback(drive), drive,
            "normal authority returns without changing the player's position");
    }
    {
        RivalObstructionHistory history;
        MeasuredTimeline s;
        auto view = Feed(history, s, 5);
        Require(view.Episodes == 1 && !s.Excludes(history),
            "first short real stopping episode recorded but not suppressing the race");
        s.LeaderSpeed = 750.0;
        view = Feed(history, s, 3);
        Require(!s.Excludes(history), "brief qualified opening between incidents");
        s.LeaderSpeed = 0.0;
        view = Feed(history, s, 3);
        Require(view.Episodes == 2 && view.Phase == Phase::Blocking,
            "second separate verified obstruction is not confused with flicker");

        auto invalid = s.Next();
        invalid.Motion.Sequence -= 1;
        Require(history.Observe(invalid).Phase == Phase::Unsupported,
            "duplicate sample discards obstruction evidence");
        invalid.Motion.Sequence -= 1;
        Require(history.Observe(invalid).Phase == Phase::Unsupported,
            "regression cannot lower sequence watermark");
        Require(!s.Excludes(history), "malformed evidence never suppresses recovery");
        view = Feed(history, s, 14);
        Require(view.Phase == Phase::Blocking, "fresh evidence can independently re-arm");

        s.LeaderAlong += 475.0;
        view = Feed(history, s, 1);
        Require(view.Phase == Phase::Monitoring && !s.Excludes(history),
            "unexplained movement without epoch change is a fresh baseline, not clearance");
    }
    {
        RivalObstructionHistory history;
        MeasuredTimeline s;
        Feed(history, s, 14);
        Require(s.Excludes(history), "test has a live obstruction");
        ++s.Placement;
        Require(Feed(history, s, 1).Episodes == 0 && !s.Excludes(history),
            "actor placement creates a separate proof epoch");
        Feed(history, s, 14);
        ++s.Actor;
        Require(!s.Excludes(history) && Feed(history, s, 1).Episodes == 0,
            "a replacement player cannot borrow past obstruction");
        s.Passing = true;
        Require(Feed(history, s, 1).Phase == Phase::Unsupported,
            "ongoing pass is outside obstruction classification");
        s.Simulation = false;
        Require(Feed(history, s, 1).Phase == Phase::Legacy,
            "Arcade ignores the model and forgets prior obstruction");
        ExpectExact(history.ApplyHandback(drive), drive, "Arcade unchanged command");
    }
    {
        RivalObstructionHistory history;
        MeasuredTimeline s;
        s.PlayerSide = 525.0;
        Require(Feed(history, s, 18).Episodes == 0,
            "slow car safely outside swept lane is not an obstruction");
        s.PlayerSide = 0.0;
        s.PlayerHeadingDelta = 180.0;
        Require(Feed(history, s, 18).Phase == Phase::Unsupported,
            "wrong-way car does not qualify as a queued same-lane leader");
        s.PlayerHeadingDelta = 0.0;
        s.RivalAlong = -590.0;
        s.LeaderAlong = -220.0;
        Require(Feed(history, s, 18).Phase == Phase::Unsupported,
            "no optional obstruction ownership around the official gate");
        auto bad = s.Next();
        bad.Motion.FrameSeconds = std::numeric_limits<double>::quiet_NaN();
        Require(history.Observe(bad).Phase == Phase::Unsupported,
            "nonfinite frame cannot establish a baseline or suppression");
    }
    return EXIT_SUCCESS;
}
