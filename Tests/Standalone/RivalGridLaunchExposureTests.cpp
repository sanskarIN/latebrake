#include "AI/RivalGridLaunchExposure.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;
using Phase = GridLaunchPhase;
constexpr double Frame = 0.05;
constexpr PilotCommand Drive{0.82, 0.16, false, false};
constexpr PilotCommand Brake{0.0, -0.52, true, false};

void Check(bool condition, const char* failure)
{
    if (!condition)
    {
        std::cerr << "RivalGridLaunchExposure FAIL: " << failure << '\n';
        std::exit(EXIT_FAILURE);
    }
}
bool Same(PilotCommand a, PilotCommand b)
{
    return a.Throttle == b.Throttle && a.Steering == b.Steering &&
        a.Brake == b.Brake && a.Arrived == b.Arrived;
}

struct MeasuredGrid final
{
    std::uint64_t FrameId = 120;
    std::uint64_t Session = 9;
    std::uint64_t RivalPlacement = 3;
    std::uint64_t PlayerPlacement = 4;
    std::uint64_t Player = 28;
    double Elapsed = 0.10;
    CircuitPose Rival = RivalStart;
    CircuitPose Human = PlayerStart;
    double RivalSpeed = 350.0;
    double PlayerSpeed = 1450.0;
    double PlayerLateralSpeed = 0.0;
    bool Local = true;
    bool Simulation = true;
    bool Priority = false;
    bool First = true;
    bool Red = false;
    int Gate = 0;

    RivalGridLaunchSample Next()
    {
        Rival.Position.X += RivalSpeed * Frame;
        Human.Position.X += PlayerSpeed * Frame;
        Human.Position.Y += PlayerLateralSpeed * Frame;
        Elapsed += Frame;
        const auto phase = Red ? RaceStartPhase::Two :
            (Elapsed <= RaceStartLights::GoVisibleSeconds ? RaceStartPhase::Go : RaceStartPhase::Racing);
        return {{Gate, Rival, Human, {RivalSpeed, 0.0}, {PlayerSpeed, PlayerLateralSpeed},
                 Frame, 650.0, Player, FrameId + 1, Simulation, true, false},
                ++FrameId, Session, RivalPlacement, PlayerPlacement, Elapsed, phase,
                Local, First, Priority};
    }
};

RivalGridLaunchDecision InduceFrontIncursion(RivalGridLaunchExposure& model,
    MeasuredGrid& observed)
{
    RivalGridLaunchDecision out{};
    for (int i = 0; i < 3; ++i)
        Check(Same(model.Apply(Drive, observed.Next()).Command, Drive),
            "staged and parallel beginnings preserve normal acceleration");
    observed.PlayerLateralSpeed = 240.0;
    for (int i = 0; i < 7; ++i)
    {
        out = model.Apply(Drive, observed.Next());
        if (i < 5)
            Check(Same(out.Command, Drive), "no pace penalty while first predicted contact is rear or side");
    }
    Check(out.Phase == Phase::Metered && out.Command.Throttle < Drive.Throttle &&
          out.Command.Steering == Drive.Steering && !out.Command.Brake,
          "only actual inward player convergence into the rival's front limits launch thrust");
    return out;
}
}

int main()
{
    using namespace latebrake;
    {
        RivalGridLaunchExposure model;
        MeasuredGrid observed;
        for (int i = 0; i < 18; ++i)
        {
            const auto parallel = model.Apply(Drive, observed.Next());
            Check(Same(parallel.Command, Drive) && parallel.PositiveThrottleCeiling == 1.0,
                "parallel launches from the actual two slots are unchanged");
        }
    }
    {
        RivalGridLaunchExposure model;
        MeasuredGrid observed;
        const auto metered = InduceFrontIncursion(model, observed);
        observed.PlayerSpeed = 2300.0;
        observed.PlayerLateralSpeed = -240.0;
        RivalGridLaunchDecision out{};
        for (int i = 0; i < 7; ++i)
            out = model.Apply(Drive, observed.Next());
        Check(out.Phase == Phase::Handback && out.PositiveThrottleCeiling > metered.PositiveThrottleCeiling,
            "only a coherently cleared corridor returns throttle, with bounded handback");
        Check(out.Command.Throttle <= Drive.Throttle && out.Command.Steering == Drive.Steering,
            "gradual handback cannot override previous steering or add propulsion");
    }
    {
        RivalGridLaunchExposure model;
        MeasuredGrid observed;
        observed.Red = true;
        for (int i = 0; i < 4; ++i)
            Check(model.Apply(Drive, observed.Next()).Phase == Phase::Unavailable,
                "red phase never authorizes launch action");
        observed.Red = false;
        observed.Local = false;
        Check(Same(model.Apply(Drive, observed.Next()).Command, Drive),
            "no real local driver pair means no permit");
        observed.Local = true;
        observed.Priority = true;
        Check(Same(model.Apply(Drive, observed.Next()).Command, Drive),
            "upstream legacy tactical owner takes full priority");
    }
    {
        RivalGridLaunchExposure model;
        MeasuredGrid observed;
        InduceFrontIncursion(model, observed);
        Check(Same(model.Apply(Brake, observed.Next()).Command, Brake),
            "rival brake and steering from earlier authority remain exact under the cap");
        auto stale = observed.Next();
        --stale.WorldFrame;
        const auto old = model.Apply(Drive, stale);
        Check(old.Phase == Phase::Unavailable && Same(old.Command, Drive),
            "duplicate world callback drops rather than reusing old metering");
        observed.PlayerPlacement++;
        Check(model.Apply(Drive, observed.Next()).Phase == Phase::AwaitingGrid,
            "new placement after the early physical grid window cannot regain prior permission");
        observed.Gate = 1;
        observed.First = false;
        Check(model.Apply(Drive, observed.Next()).Phase == Phase::Unavailable,
            "after a real gate, grid control has no further authority");
        observed.Simulation = false;
        Check(model.Apply(Drive, observed.Next()).Phase == Phase::Legacy,
            "Arcade remains unchanged");
    }
    {
        RivalGridLaunchExposure model;
        MeasuredGrid observed;
        observed.Human.Position.X += 650.0;
        Check(model.Apply(Drive, observed.Next()).Phase == Phase::AwaitingGrid,
            "a displaced car cannot fabricate an authentic pair staged at the grid");
        observed.Human.Position = PlayerStart.Position;
        observed.Elapsed = 0.9;
        Check(model.Apply(Drive, observed.Next()).Phase == Phase::AwaitingGrid,
            "late even-valid poses do not re-arm this start window");
    }
    {
        RivalGridLaunchExposure model;
        MeasuredGrid observed;
        InduceFrontIncursion(model, observed);
        const double sameElapsed = observed.Elapsed;
        auto repeatedClock = observed.Next();
        repeatedClock.AuthoritativeElapsedSeconds = sameElapsed;
        auto noClock = model.Apply(Drive, repeatedClock);
        Check(noClock.Phase == Phase::AwaitingGrid && Same(noClock.Command, Drive),
            "repeated authoritative clock value cannot keep a previously metered launch");
        ++observed.Session;
        observed.Rival = RivalStart;
        observed.Human = PlayerStart;
        observed.Elapsed = 0.1;
        const auto restarted = model.Apply(Drive, observed.Next());
        Check(restarted.Phase == Phase::Observing && Same(restarted.Command, Drive),
            "authentic restart is a clean anchor, never a carried throttle event");
    }
    return EXIT_SUCCESS;
}
