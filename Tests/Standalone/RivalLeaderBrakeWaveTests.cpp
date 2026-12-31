#include "AI/FleetLineAim.h"
#include "AI/RivalLeaderBrakeWave.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;
using Phase = LeaderBrakeWavePhase;
constexpr double Dt = 0.05;
constexpr PilotCommand Drive{0.78, -0.23, false, false};

void Check(bool condition, const char* message)
{
    if (!condition)
    {
        std::cerr << "RivalLeaderBrakeWave FAIL: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

bool Same(PilotCommand a, PilotCommand b)
{
    return a.Throttle == b.Throttle && a.Steering == b.Steering &&
        a.Brake == b.Brake && a.Arrived == b.Arrived;
}

struct Following final
{
    int Gate = 0;
    std::uint64_t Frame = 52;
    std::uint64_t RivalPlacement = 9;
    std::uint64_t PlayerPlacement = 4;
    std::uint64_t Actor = 20;
    double OwnAlong = -4330.0;
    double LeadAlong = -2800.0;
    double OwnSpeed = 1100.0;
    double LeadSpeed = 1450.0;
    double LeadSide = 0.0;
    double LeadLateralSpeed = 0.0;
    double LeadHeadingDifference = 0.0;
    double PhysicalDecel = 800.0;
    bool Grounded = true;
    bool Simulation = true;
    bool Priority = false;
    bool Passing = false;

    RivalLeaderDecelerationSample Next(double leaderDecel = 0.0)
    {
        const auto road = DescribeFleetIncomingStraight(Gate);
        OwnAlong += OwnSpeed * Dt;
        const double old = LeadSpeed;
        LeadSpeed -= leaderDecel * Dt;
        LeadAlong += (old + LeadSpeed) * 0.5 * Dt;
        LeadSide += LeadLateralSpeed * Dt;
        return {{Gate, {FleetLaneWorld(road, OwnAlong, 0.0), road.Heading},
            {FleetLaneWorld(road, LeadAlong, LeadSide), road.Heading + LeadHeadingDifference},
            {road.Forward.X * OwnSpeed, road.Forward.Y * OwnSpeed},
            {road.Forward.X * LeadSpeed + road.Right.X * LeadLateralSpeed,
             road.Forward.Y * LeadSpeed + road.Right.Y * LeadLateralSpeed},
            Dt, PhysicalDecel, Actor, Frame + 1, Simulation, true, Passing},
            ++Frame, RivalPlacement, PlayerPlacement, Grounded, Priority};
    }
};

RivalLeaderBrakeWaveDecision Establish(RivalLeaderBrakeWave& model, Following& s)
{
    for (int i = 0; i < 4; ++i)
        Check(Same(model.Apply(Drive, s.Next()).Command, Drive),
              "steady aligned lead cannot manufacture a brake wave");
    for (int i = 0; i < 2; ++i)
    {
        const auto warming = model.Apply(Drive, s.Next(1200.0));
        Check(warming.Phase == Phase::Gathering && Same(warming.Command, Drive),
            "two frames of slowdown are insufficient");
    }
    const auto lifted = model.Apply(Drive, s.Next(1200.0));
    Check(lifted.Phase == Phase::Lift && lifted.Forecast.ExtraRisk &&
          lifted.Forecast.ConstantGapCm > lifted.Forecast.ProjectedGapCm &&
          lifted.Command.Throttle < Drive.Throttle && lifted.Command.Steering == Drive.Steering &&
          !lifted.Command.Brake && !lifted.Command.Arrived,
          "sustained actual leader deceleration adds a lift without creating a brake or steering request");
    return lifted;
}
}

int main()
{
    using namespace latebrake;
    for (const int gate : {0, 2})
    {
        RivalLeaderBrakeWave model;
        Following s;
        s.Gate = gate;
        const auto lift = Establish(model, s);
        for (int i = 0; i < 3; ++i)
        {
            const auto stable = model.Apply(Drive, s.Next());
            Check(stable.Phase == Phase::ClearDwell &&
                  stable.PositiveThrottleCeiling == lift.PositiveThrottleCeiling,
                "one or two restored frames do not immediately give the throttle back");
        }
        const auto release = model.Apply(Drive, s.Next());
        Check(release.Phase == Phase::Handback &&
              release.PositiveThrottleCeiling > lift.PositiveThrottleCeiling &&
              release.Command.Throttle <= Drive.Throttle,
              "same clear measured corridor permits progressive ceiling release");
    }
    {
        RivalLeaderDecelerationEvidence evidence;
        Following s;
        s.LeadSpeed = 1850.0;
        evidence.Observe(s.Next());
        for (int i = 0; i < 13; ++i)
        {
            const auto observed = evidence.Observe(s.Next(780.0));
            if (i >= 2)
                Check(observed.State == LeaderDecelerationState::Confirmed &&
                    observed.MeasuredDecelerationCmS2 > 760.0 && observed.ObservedSeconds <= 0.451,
                    "rolling confirmed evidence never has a periodic blind gap at the window bound");
        }
    }
    {
        const RivalLeaderDeceleration proof{LeaderDecelerationState::Confirmed,
            1060.0, 1100.0, 1270.0, 1200.0, 0.15};
        const auto normal = ForecastLeaderBrakeWave(proof, 1200.0);
        const auto faded = ForecastLeaderBrakeWave(proof, 280.0);
        Check(normal.ExtraRisk && faded.ExtraRisk &&
              faded.ThrottleCeiling <= normal.ThrottleCeiling,
              "real measured weaker deceleration cannot improve projected lift");
        auto alreadyUnsafe = proof;
        alreadyUnsafe.BumperGapCm = 250.0;
        const auto old = ForecastLeaderBrakeWave(alreadyUnsafe, 1200.0);
        Check(old.Available && !old.ExtraRisk && old.ThrottleCeiling == 1.0,
              "old constant-velocity close gap is still the prior safety owner's responsibility");
        auto stopping = proof;
        stopping.BumperGapCm = 1350.0;
        stopping.RivalForwardCmS = 650.0;
        stopping.LeaderForwardCmS = 410.0;
        stopping.MeasuredDecelerationCmS2 = 1800.0;
        const auto forecast = ForecastLeaderBrakeWave(stopping, 750.0);
        const double inferredTravel = forecast.ProjectedGapCm - stopping.BumperGapCm +
            stopping.RivalForwardCmS * forecast.HorizonSeconds;
        Check(forecast.Available && inferredTravel >= 0.0 && inferredTravel < 75.0,
            "temporary braking projection stops at zero and never invents reverse travel");
    }
    {
        RivalLeaderBrakeWave model;
        Following s;
        Establish(model, s);
        const PilotCommand emergency{0.0, 0.57, true, false};
        Check(Same(model.Apply(emergency, s.Next(1200.0)).Command, emergency),
            "existing emergency brake and steer remain exact");
        s.Priority = true;
        Check(Same(model.Apply(Drive, s.Next(1200.0)).Command, Drive),
            "different existing tactical owner bypasses supplemental headway");
        s.Priority = false;
        s.Passing = true;
        Check(Same(model.Apply(Drive, s.Next(1200.0)).Command, Drive),
            "proposed/active approved passing does not become following evidence");
    }
    {
        RivalLeaderBrakeWave model;
        Following s;
        Establish(model, s);
        auto duplicate = s.Next();
        duplicate.WorldFrame--;
        Check(Same(model.Apply(Drive, duplicate).Command, Drive),
            "same-world-frame stale callback cannot reuse a brake wave");
        ++s.PlayerPlacement;
        Check(Same(model.Apply(Drive, s.Next(1200.0)).Command, Drive),
            "actual moved player needs new observations from zero");
        s.Grounded = false;
        Check(Same(model.Apply(Drive, s.Next(1200.0)).Command, Drive),
            "old data cannot stand in for missing chassis evidence");
        s.Grounded = true;
        s.PhysicalDecel = std::numeric_limits<double>::quiet_NaN();
        Check(Same(model.Apply(Drive, s.Next(1200.0)).Command, Drive),
            "unknown physical braking capacity cannot retain an optional lift");
        s.Simulation = false;
        Check(model.Apply(Drive, s.Next()).Phase == Phase::Legacy,
            "Arcade stays a field-for-field pass-through");
    }
    {
        RivalLeaderDecelerationEvidence evidence;
        Following s;
        s.LeadHeadingDifference = 180.0;
        for (int i = 0; i < 5; ++i)
            Check(evidence.Observe(s.Next(1200.0)).State == LeaderDecelerationState::Unavailable,
                "wrong-heading and unrelated oncoming projections are not following");
    }
    return EXIT_SUCCESS;
}
