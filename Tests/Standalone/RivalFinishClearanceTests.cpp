#include "AI/RivalFinishClearance.h"
#include "AI/FleetLineAim.h"
#include "AI/RivalRouteProgress.h"

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace
{
using namespace latebrake;

constexpr double Frame = 0.05;

void Check(bool ok, const char* reason)
{
    if (ok) return;
    std::cerr << "RivalFinishClearance FAIL: " << reason << '\n';
    std::exit(EXIT_FAILURE);
}

RivalFinishClearanceSample Measured(int gate, double speed = 450.0,
    double initialProgress = 60.0, double playerStation = -750.0,
    double playerSpeed = 950.0)
{
    const auto frame = DescribeFleetIncomingStraight(gate);
    return {{FleetLaneWorld(frame, initialProgress, 0.0), frame.Heading},
            {FleetLaneWorld(frame, playerStation, 0.0), frame.Heading},
            {speed * frame.Forward.X, speed * frame.Forward.Y},
            {playerSpeed * frame.Forward.X, playerSpeed * frame.Forward.Y},
            Frame, 800.0, 3, 51, 7, true, true, true, true, true};
}

void Advance(RivalFinishClearanceSample& s)
{
    s.Rival.Position.X += s.RivalVelocity.X * Frame;
    s.Rival.Position.Y += s.RivalVelocity.Y * Frame;
    s.Player.Position.X += s.PlayerVelocity.X * Frame;
    s.Player.Position.Y += s.PlayerVelocity.Y * Frame;
}

void OnlyMeasuredClosureThenSafeStop()
{
    for (int gate = 0; gate < CircuitGateCount; ++gate)
    {
        RivalFinishClearance clearance;
        auto sample = Measured(gate);
        Check(clearance.Observe(sample).Status == RivalFinishClearanceStatus::Inactive,
              "an otherwise suitable pose cannot arm from static geometry");
        clearance.BeginAtVerifiedFinish(gate);
        auto result = clearance.Observe(sample);
        const double expectedStop = 450.0 * .10 + (450.0 * 450.0) / (2.0 * 800.0);
        Check(result.Status == RivalFinishClearanceStatus::Coasting && !result.Brake &&
              std::abs(result.StoppingReserveCm - expectedStop) < 1.0e-8 &&
              std::abs(result.PlaneProgressCm - 60.0) < 1.0e-8,
              "all four measured authored slabs permit neutral clearance with real stop reserve");
        for (int frame = 0; frame < 12 && !result.Brake; ++frame)
        {
            Advance(sample);
            result = clearance.Observe(sample);
        }
        Check(result.Status == RivalFinishClearanceStatus::Cleared && result.Brake &&
              result.PlaneProgressCm >= RivalFinishClearance::ClearPlaneProgressCm &&
              !clearance.Active(),
              "only actual measured motion clears the plane and then braking resumes");
        Check(clearance.Observe(sample).Brake,
              "one verified finish cannot be re-confirmed by a vehicle pose");
    }
}

void FailClosedToOrdinaryFinishBrake()
{
    RivalFinishClearance clearance;
    auto sample = Measured(3);
    clearance.BeginAtVerifiedFinish(3);
    sample.RaceStillOpen = false;
    const auto closed = clearance.Observe(sample);
    Check(closed.Status == RivalFinishClearanceStatus::RaceClosed && closed.Brake &&
          !clearance.Active(), "official human race closure forbids neutral rollout");

    sample = Measured(3);
    clearance.BeginAtVerifiedFinish(3);
    sample.Simulation = false;
    Check(clearance.Observe(sample).Status == RivalFinishClearanceStatus::Legacy,
          "Arcade holds ordinary finish braking");

    sample = Measured(3, 450.0, 60.0, -750.0, 450.0);
    clearance.BeginAtVerifiedFinish(3);
    Check(clearance.Observe(sample).Status == RivalFinishClearanceStatus::NoClosingPlayer,
          "speed-matched player cannot make the rival release its original brake");

    sample = Measured(3);
    sample.MeasuredDecelerationCmS2 = 300.0;
    clearance.BeginAtVerifiedFinish(3);
    Check(clearance.Observe(sample).Status == RivalFinishClearanceStatus::InsufficientStoppingRunway,
          "weak measured braking never authorizes clearance into the real slab boundary");

    sample = Measured(3);
    sample.Player.Position.X += 500.0;
    clearance.BeginAtVerifiedFinish(3);
    Check(clearance.Observe(sample).Brake,
          "an adjacent lane, even physically present, cannot justify clearing the plane");

    sample = Measured(3);
    sample.PavedPhysicsReady = false;
    clearance.BeginAtVerifiedFinish(3);
    Check(clearance.Observe(sample).Status == RivalFinishClearanceStatus::Unavailable,
          "unqualified paved support cannot lift ordinary brake");

    sample = Measured(3);
    sample.FrameSeconds = 0.25;
    clearance.BeginAtVerifiedFinish(3);
    Check(clearance.Observe(sample).Status == RivalFinishClearanceStatus::Unavailable,
          "hitch cannot extend a momentary finish clearance");
}

void PlacementAndTimeDoNotCreateAnotherFinish()
{
    RivalFinishClearance clearance;
    auto sample = Measured(0);
    clearance.BeginAtVerifiedFinish(0);
    Check(!clearance.Observe(sample).Brake, "placement test begins with a real neutral coast");
    Advance(sample);
    ++sample.PlayerPlacement;
    Check(clearance.Observe(sample).Status == RivalFinishClearanceStatus::Unavailable,
          "same driver teleported/recovered cannot continue supplying closure evidence");

    sample = Measured(0);
    clearance.BeginAtVerifiedFinish(0);
    clearance.Observe(sample);
    Advance(sample);
    ++sample.RivalPlacement;
    Check(clearance.Observe(sample).Status == RivalFinishClearanceStatus::Unavailable,
          "same rival placement change invalidates the runoff corridor");

    sample = Measured(0, 260.0, 0.0, -700.0, 460.0);
    clearance.BeginAtVerifiedFinish(0);
    auto age = clearance.Observe(sample);
    for (int i = 0; i < 15 && !age.Brake; ++i)
    {
        Advance(sample);
        age = clearance.Observe(sample);
    }
    Check(age.Status == RivalFinishClearanceStatus::Expired &&
          age.Brake && !clearance.Active(),
          "insufficient actual progress cannot extend the subsecond coast indefinitely");

    RivalRouteProgress route(1, 1);
    const auto finish = route.ObserveVerifiedGate(10.0, 450.0, Frame, true);
    Check(finish.Completed && route.IsFinished(), "independent physical gate authorizes own finish");
    sample = Measured(0);
    clearance.BeginAtVerifiedFinish(0);
    Check(!clearance.Observe(sample).Brake && route.IsFinished() &&
          route.GetCompletedLaps() == 1 && route.GetRecoveryCount() == 0,
          "optional motion cannot change either completion or recovery accounting");
}
} // namespace

int main()
{
    OnlyMeasuredClosureThenSafeStop();
    FailClosedToOrdinaryFinishBrake();
    PlacementAndTimeDoNotCreateAnotherFinish();
    std::cout << "Neutral verified-rival finish clearance passed.\n";
    return EXIT_SUCCESS;
}
