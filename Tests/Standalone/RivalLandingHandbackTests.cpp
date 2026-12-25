#include "AI/RivalLandingHandback.h"
#include "Vehicles/DriverInputSafety.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using latebrake::PilotCommand;
using latebrake::RivalLandingDecision;
using latebrake::RivalLandingHandback;
using latebrake::RivalLandingObservation;
using Phase = latebrake::RivalLandingPhase;
constexpr double Dt = 0.05;
constexpr PilotCommand Drive{0.82, -0.36, false, false};
constexpr PilotCommand Brake{0.11, 0.56, true, false};
constexpr PilotCommand Arrival{0.0, -0.51, false, true};

void Check(bool condition, const char* why)
{
    if (!condition)
    {
        std::cerr << "RivalLandingHandback FAIL: " << why << '\n';
        std::exit(EXIT_FAILURE);
    }
}

bool Same(PilotCommand a, PilotCommand b)
{
    return a.Throttle == b.Throttle && a.Steering == b.Steering &&
        a.Brake == b.Brake && a.Arrived == b.Arrived;
}

struct ContactTimeline final
{
    std::uint64_t Frame = 0;
    std::uint64_t Placement = 7;
    double Z = 180.0;
    double LastSpeed = 0.0;
    bool Simulation = true;
    bool Live = true;

    RivalLandingObservation Next(int probes, double speed)
    {
        constexpr int traction[] = {0, 0, 45, 75, 100};
        Z += (LastSpeed + speed) * 0.5 * Dt;
        LastSpeed = speed;
        return {++Frame, Placement, Dt, Z, speed,
                probes, traction[probes], Simulation, true, Live};
    }
};

RivalLandingDecision Airborne(RivalLandingHandback& model, ContactTimeline& s)
{
    for (int i = 0; i < 5; ++i)
        Check(Same(model.Apply(Drive, s.Next(4, 0.0)).Command, Drive),
              "ordinary supported running leaves the original command exact");
    const auto transient = model.Apply(Drive, s.Next(1, 245.0));
    Check(transient.Phase == Phase::PossibleFlight && Same(transient.Command, Drive),
          "a single unsupported sample cannot invent a launch");
    const auto neutral = model.Apply(Drive, s.Next(0, 240.0));
    Check(neutral.Phase == Phase::NeutralInFlight &&
          neutral.Command.Throttle == 0.0 && neutral.PositiveThrottleMemoryCeiling == 0.0,
          "continuous accepted loss of supporting probes with actual vertical excursion");
    Check(neutral.Command.Steering == Drive.Steering && !neutral.Command.Brake,
          "flight neutralization cannot add brake or steer");
    return neutral;
}
}

int main()
{
    using namespace latebrake;
    {
        RivalLandingHandback model;
        ContactTimeline s;
        Airborne(model, s);
        // Previous physics Tick still read no support; today's base Tick
        // will evaluate contact AFTER it computes its real throttle filter.
        const auto lastAirSnapshot = model.Apply(Drive, s.Next(0, -240.0));
        const double priorAirFilter = 0.81;
        const double leaking = SmoothThrottle(priorAirFilter, lastAirSnapshot.Command.Throttle, Dt);
        const double capped = SmoothThrottle(
            std::min(priorAirFilter, lastAirSnapshot.PositiveThrottleMemoryCeiling),
            lastAirSnapshot.Command.Throttle, Dt);
        Check(leaking > 0.5 && capped == 0.0,
            "exact original smoother leaks old motor command without the before-base cap");
        Check(Same(model.Apply(Brake, s.Next(2, -250.0)).Command, Brake),
            "partial touchdown on existing brake preserves its command");
        for (int i = 0; i < 2; ++i)
        {
            const auto settling = model.Apply(Drive, s.Next(2, 40.0));
            Check(settling.Phase == Phase::Settling && settling.Command.Throttle == 0.0,
                "partial supported touchdown cannot hand back before dwell and frame floors");
        }
        const auto firstReturn = model.Apply(Drive, s.Next(3, 30.0));
        Check(firstReturn.Phase == Phase::ProgressiveReturn &&
              firstReturn.Command.Throttle > 0.0 && firstReturn.Command.Throttle < 0.25,
              "three coherent settled frames initiate a small progressive handback");
        const auto more = model.Apply(Drive, s.Next(4, 5.0));
        Check(more.Command.Throttle > firstReturn.Command.Throttle,
              "stable physical support progressively restores already requested throttle");
        const auto bounce = model.Apply(Drive, s.Next(1, -195.0));
        Check(bounce.Phase == Phase::NeutralInFlight &&
              bounce.PositiveThrottleMemoryCeiling == 0.0,
              "real loss of support during ramp immediately cancels old handback");
        for (int i = 0; i < 18; ++i)
            model.Apply(Drive, s.Next(4, 0.0));
        Check(Same(model.Apply(Drive, s.Next(4, 0.0)).Command, Drive),
              "steady supported motion restores exact legacy command");
    }
    {
        RivalLandingHandback model;
        ContactTimeline s;
        for (int i = 0; i < 10; ++i)
            Check(Same(model.Apply(Drive, s.Next(0, -220.0)).Command, Drive),
                  "spawn or teleported airborne pose is not a proven loss of existing contact");
        for (int i = 0; i < 6; ++i)
            model.Apply(Drive, s.Next(3, 0.0));
        for (int i = 0; i < 8; ++i)
            Check(Same(model.Apply(Drive, s.Next(1, 0.0)).Command, Drive),
                  "slow edge balance or noisy single probe must not cut propulsion");
    }
    {
        RivalLandingHandback model;
        ContactTimeline s;
        Airborne(model, s);
        auto malformed = s.Next(2, 0.0);
        malformed.ContactTractionPercent = 100;
        Check(model.Apply(Drive, malformed).Phase == Phase::Unavailable,
              "malformed contact telemetry cannot retain an airborne throttle override");
        malformed.FrameSeconds = std::numeric_limits<double>::quiet_NaN();
        malformed.ContactTractionPercent = 45;
        Check(model.Apply(Drive, malformed).Phase == Phase::Unavailable,
              "duplicate corrupted observation cannot lower the frame watermark");
        Check(Same(model.Apply(Drive, s.Next(2, 0.0)).Command, Drive),
              "fresh baseline does not inherit earlier flight");
        ++s.Placement;
        Check(Same(model.Apply(Drive, s.Next(0, -200.0)).Command, Drive),
              "actual own placement revision starts a fresh event epoch");
        s.Live = false;
        Check(model.Apply(Drive, s.Next(0, -200.0)).Phase == Phase::Unavailable,
              "unavailable physics readout is not zero grounded probes");
    }
    {
        RivalLandingHandback model;
        ContactTimeline s;
        Airborne(model, s);
        Check(Same(model.Apply(Arrival, s.Next(0, -210.0)).Command, Arrival),
              "existing route arrival remains exact");
        RivalLandingDecision release;
        for (int i = 0; i < 56; ++i)
            release = model.Apply(Drive, s.Next(0, -210.0));
        Check(release.Phase == Phase::Expired && Same(release.Command, Drive),
              "bounded state relinquishes unusually prolonged loss of real support");
        s.Simulation = false;
        auto arcade = model.Apply(Drive, s.Next(0, 210.0));
        Check(arcade.Phase == Phase::Legacy && Same(arcade.Command, Drive) &&
              arcade.PositiveThrottleMemoryCeiling == 1.0,
              "Arcade leaves both original requested and filtered axes alone");
    }
    return EXIT_SUCCESS;
}
