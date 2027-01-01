#include "AI/RivalRouteProgress.h"
#include "AI/RivalRejoinPace.h"
#include "AI/SingleRivalRecoverySelection.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
void Check(bool ok, const char* reason)
{
    if (!ok)
    {
        std::cerr << "RivalNoApproachRecovery FAIL: " << reason << '\n';
        std::exit(EXIT_FAILURE);
    }
}
}

int main()
{
    using latebrake::RivalRouteProgress;

    RivalRouteProgress trapped;
    for (int frame = 0; frame < 159; ++frame)
    {
        const auto observation = trapped.Observe(3200.0, 1400.0, 0.05);
        Check(!observation.NeedsRecovery && !observation.Advanced &&
              trapped.GetRecoveryCount() == 0,
              "moving against wall cannot teleport before eight seconds");
    }
    Check(trapped.NoApproachObservationSeconds() >= 7.94,
          "fast but non-approaching car accumulates continuous stall time");
    const auto first = trapped.Observe(3200.0, 1400.0, 0.05);
    Check(first.NeedsRecovery && trapped.HasPendingRecovery() &&
          trapped.GetRecoveryCount() == 1,
          "speed alone must not suppress verified recovery after eight seconds");
    Check(!trapped.Observe(300.0, 1400.0, 8.0).Advanced &&
          !trapped.Observe(3200.0, 1400.0, 8.0).NeedsRecovery,
          "pending physical teleport blocks new laps and duplicate requests");
    Check(trapped.ReportRecoveryResult(false) &&
          trapped.GetFailedRecoveryCount() == 1 &&
          !trapped.HasPendingRecovery(),
          "failed high-speed recovery consumes the same auditable budget");
    for (int i = 0; i < 159; ++i)
    {
        Check(!trapped.Observe(3200.0, 1400.0, 0.05).NeedsRecovery,
              "fresh failed-recovery interval is mandatory");
    }
    Check(trapped.Observe(3200.0, 1400.0, 0.05).NeedsRecovery &&
          trapped.ReportRecoveryResult(true) &&
          trapped.GetSuccessfulRecoveryCount() == 1 &&
          trapped.GetFailedRecoveryCount() == 1,
          "verified retry succeeds only after fresh observed non-approach");

    // A small loop around the same position may have substantial measured
    // velocity but never approach its next checkpoint by 260cm.
    RivalRouteProgress circling;
    for (int i = 0; i < 159; ++i)
    {
        const double distance = 3300.0 +
            150.0 * std::sin(static_cast<double>(i) * 0.08);
        Check(!circling.Observe(distance, 1500.0, 0.05).NeedsRecovery,
              "small-radius looping is not healthy waypoint progress");
    }
    Check(circling.Observe(3300.0, 1500.0, 0.05).NeedsRecovery,
          "circling rival eventually requests controlled recovery");

    // Hundreds of genuine approach samples cannot accumulate artificial
    // stalled time. Meaningful 260cm progress repeatedly resets the window.
    RivalRouteProgress progressing;
    for (int i = 0; i < 200; ++i)
    {
        const double distance = 15000.0 - 30.0 * static_cast<double>(i);
        Check(!progressing.Observe(distance, 1800.0, 0.05).NeedsRecovery,
              "real gate approach must never trigger high-speed recovery");
    }
    Check(progressing.GetRecoveryCount() == 0,
          "successful approach spends no recovery budget");
    progressing.Reset();
    Check(progressing.NoApproachObservationSeconds() == 0.0,
          "race reset clears the previous high-speed stall observation");

    RivalRouteProgress smallMovement;
    for (int i = 0; i < 159; ++i)
    {
        Check(!smallMovement.Observe(
            4000.0 - (i % 3) * 20.0, 1200.0, 0.05).NeedsRecovery,
            "small waypoint jitter does not count as an actual approach");
    }
    Check(smallMovement.Observe(4000.0, 1200.0, 0.05).NeedsRecovery,
          "oscillating small distance samples must not reset stall timer");

    RivalRouteProgress frameHitch;
    for (int i = 0; i < 100; ++i)
    {
        frameHitch.Observe(4000.0, 1400.0, 0.05);
    }
    Check(frameHitch.NoApproachObservationSeconds() > 4.9,
          "regular physical frames establish a real non-approach observation");
    frameHitch.Observe(4000.0, 1400.0, 0.11);
    Check(frameHitch.NoApproachObservationSeconds() == 0.0,
          "invalid long frame cannot certify continuous high-speed stall");
    for (int i = 0; i < 159; ++i)
    {
        Check(!frameHitch.Observe(4000.0, 1400.0, 0.05).NeedsRecovery,
              "new clean eight-second window required after frame hitch");
    }
    Check(frameHitch.Observe(4000.0, 1400.0, 0.05).NeedsRecovery,
          "clean continuous observation eventually permits recovery");

    // The production-only verified path is stricter than historical
    // synthetic Observe calls: no moving/stationary recovery via a hitch.
    RivalRouteProgress verifiedHitch;
    Check(!verifiedHitch.ObserveVerifiedGate(
                3000.0, 0.0, 20.0, false).NeedsRecovery &&
          verifiedHitch.GetRecoveryCount() == 0,
          "one giant physical frame never earns a rival recovery");
    for (int i = 0; i < 79; ++i)
    {
        Check(!verifiedHitch.ObserveVerifiedGate(
                    3000.0, 0.0, 0.10, false).NeedsRecovery,
              "stationary physical observation requires a clean eight seconds");
    }
    Check(!verifiedHitch.ObserveVerifiedGate(
                3000.0, 0.0, 0.12, false).NeedsRecovery &&
          verifiedHitch.GetRecoveryCount() == 0,
          "late stationary-frame hitch discards old recovery credit");
    for (int i = 0; i < 79; ++i)
    {
        Check(!verifiedHitch.ObserveVerifiedGate(
                    3000.0, 0.0, 0.10, false).NeedsRecovery,
              "fresh stationary observation cannot inherit pre-hitch frames");
    }
    Check(verifiedHitch.ObserveVerifiedGate(
              3000.0, 0.0, 0.10, false).NeedsRecovery &&
          verifiedHitch.GetRecoveryCount() == 1,
          "only eighty new qualified frames authorize a stationary recovery");

    // Pause or menu may skip physics observations entirely. The real
    // Unreal not-ready branch must suspend both continuous stall windows.
    RivalRouteProgress pauseAtSevenSeconds;
    for (int i = 0; i < 79; ++i)
    {
        Check(!pauseAtSevenSeconds.ObserveVerifiedGate(
                    3000.0, 0.0, 0.10, false).NeedsRecovery,
              "pre-pause stationary time needs qualified frames");
    }
    pauseAtSevenSeconds.SuspendObservation();
    Check(!pauseAtSevenSeconds.HasPendingRecovery() &&
          pauseAtSevenSeconds.GetRecoveryCount() == 0,
          "focus loss cannot fabricate a pending recovery");
    for (int i = 0; i < 79; ++i)
    {
        Check(!pauseAtSevenSeconds.ObserveVerifiedGate(
                    3000.0, 0.0, 0.10, false).NeedsRecovery,
              "post-resume stationary time starts from zero");
    }
    Check(pauseAtSevenSeconds.ObserveVerifiedGate(
              3000.0, 0.0, 0.10, false).NeedsRecovery,
          "a new uninterrupted eight seconds permits post-pause recovery");
    Check(pauseAtSevenSeconds.ReportRecoveryResult(true),
          "physical recovery outcome still needs explicit acknowledgement");

    RivalRouteProgress movingPause;
    for (int i = 0; i < 159; ++i)
    {
        Check(!movingPause.ObserveVerifiedGate(
                    3400.0, 1500.0, 0.05, false).NeedsRecovery,
              "moving rival can accumulate verified no-approach samples");
    }
    movingPause.SuspendObservation();
    Check(movingPause.NoApproachObservationSeconds() == 0.0,
          "menu interruption clears prior high-speed stall history");
    for (int i = 0; i < 159; ++i)
    {
        Check(!movingPause.ObserveVerifiedGate(
                    3400.0, 1500.0, 0.05, false).NeedsRecovery,
              "post-resume moving recovery requires new observations");
    }
    Check(movingPause.ObserveVerifiedGate(
              3400.0, 1500.0, 0.05, false).NeedsRecovery,
          "new continuous moving stall can use audited recovery budget");

    RivalRouteProgress preservedRoute(4, 3);
    Check(preservedRoute.ObserveVerifiedGate(
              100.0, 1600.0, 0.016, true).Advanced,
          "valid gate advances the same route before interruption");
    preservedRoute.SuspendObservation();
    Check(preservedRoute.GetNextWaypoint() == 1 &&
          preservedRoute.GetCompletedLaps() == 0 &&
          preservedRoute.GetRecoveryCount() == 0,
          "suspension preserves credited gates, laps and recovery budget");

    RivalRouteProgress marginal;
    for (int i = 0; i < 500; ++i)
    {
        Check(!marginal.Observe(4000.0, 300.0, 0.05).NeedsRecovery,
              "low non-stationary crawl does not assert high-speed spinning");
    }
    Check(marginal.GetRecoveryCount() == 0,
          "marginal-speed observations never authorize this new recovery");
    Check(!marginal.Observe(4000.0, 0.0, 7.9).NeedsRecovery &&
          marginal.Observe(4000.0, 0.0, 0.1).NeedsRecovery,
          "original stationary eight-second recovery remains intact");

    RivalRouteProgress invalid;
    for (int i = 0; i < 140; ++i)
    {
        invalid.Observe(6000.0, 1800.0, 0.05);
    }
    const double nan = std::numeric_limits<double>::quiet_NaN();
    Check(!invalid.Observe(nan, 1800.0, 0.05).NeedsRecovery &&
          invalid.NoApproachObservationSeconds() == 0.0,
          "invalid waypoint distance clears stale no-approach authority");
    Check(!invalid.Observe(6000.0, 1800.0, 0.05).NeedsRecovery,
          "invalid data cannot authorize a same-frame recovery");
    invalid.Reset();
    for (int i = 0; i < 140; ++i)
    {
        invalid.Observe(6000.0, 1800.0, 0.05);
    }
    Check(!invalid.Observe(60000.0, 1800.0, 0.05).NeedsRecovery &&
          invalid.NoApproachObservationSeconds() == 0.0,
          "implausible target range cannot manufacture route stall evidence");
    invalid.Configure(4, 2);
    Check(invalid.GetRecoveryCount() == 0 &&
          invalid.NoApproachObservationSeconds() == 0.0,
          "event reconfiguration cannot carry old rival stall state");

    RivalRouteProgress arrival(4, 2);
    for (int i = 0; i < 130; ++i)
    {
        arrival.Observe(3400.0, 1200.0, 0.05);
    }
    Check(arrival.Observe(400.0, 1200.0, 0.05).Advanced &&
          arrival.GetNextWaypoint() == 1 &&
          arrival.NoApproachObservationSeconds() == 0.0,
          "real checkpoint arrival clears old waypoint stall history");
    for (int i = 0; i < 159; ++i)
    {
        Check(!arrival.Observe(3400.0, 1200.0, 0.05).NeedsRecovery,
              "new waypoint must establish its own fresh observation window");
    }
    Check(arrival.Observe(3400.0, 1200.0, 0.05).NeedsRecovery,
          "non-approach can then recover safely at the new waypoint");

    // 200000 real-pattern samples: forward progress >260cm every few
    // frames must never be mistaken for high-speed looping.
    RivalRouteProgress healthy;
    for (int i = 0; i < 200000; ++i)
    {
        if (i % 200 == 0)
        {
            healthy.Reset();
        }
        const int frame = i % 200;
        const double distance = 17000.0 - frame * 30.0;
        const auto o = healthy.Observe(distance, 1550.0, 0.05);
        Check(!o.NeedsRecovery && !o.Advanced && !o.Completed,
              "200000 approaching frames preserve valid rival route progress");
    }

    // 200000 continuous wall-slide frames must each consume exactly one
    // budget slot per eight seconds and report outcomes synchronously.
    RivalRouteProgress longStall;
    int issued = 0;
    for (int i = 0; i < 200000; ++i)
    {
        const auto o = longStall.Observe(3900.0, 1500.0, 0.05);
        Check(!o.Advanced && !o.Completed, "wall sliding never earns laps");
        if (o.NeedsRecovery)
        {
            Check(longStall.HasPendingRecovery(),
                  "every requested teleport has a pending audited outcome");
            Check(longStall.ReportRecoveryResult((issued % 2) == 0),
                  "every counted attempt must be synchronously acknowledged");
            ++issued;
        }
    }
    Check(issued == 1250 &&
          longStall.GetRecoveryCount() == 1250 &&
          longStall.GetSuccessfulRecoveryCount() == 625 &&
          longStall.GetFailedRecoveryCount() == 625 &&
          !longStall.HasPendingRecovery(),
          "200000 moving-but-stranded samples conserve the recovery budget");

    std::cout << "RivalNoApproachRecovery: 400000 stress samples passed (no Unreal)\n";
    // A genuine commanded traffic hold is not a stalled chassis; both
    // legacy recovery clocks must restart when the observation is qualified.
    for (const double speed : {0.0, 900.0})
    {
        latebrake::RivalRouteProgress held(4, 3);
        for (int frame = 0; frame < 79; ++frame)
        {
            Check(!held.ObserveVerifiedGate(8000.0, speed, 0.1, false)
                         .NeedsRecovery,
                    "first 7.9 seconds cannot request recovery");
        }
        for (int frame = 0; frame < 160; ++frame)
        {
            const auto deferred = held.ObserveVerifiedGate(
                8000.0, speed, 0.1, false, true);
            Check(!deferred.NeedsRecovery && !deferred.Advanced &&
                    held.NoApproachObservationSeconds() == 0.0 &&
                    held.GetRecoveryCount() == 0,
                    "traffic hold never grants gates or consumes recovery budget");
        }
        for (int frame = 0; frame < 79; ++frame)
        {
            Check(!held.ObserveVerifiedGate(8000.0, speed, 0.1, false)
                         .NeedsRecovery,
                    "stale pre-hold stall time cannot carry into rejoin");
        }
        Check(held.ObserveVerifiedGate(8000.0, speed, 0.1, false)
                    .NeedsRecovery &&
                held.GetRecoveryCount() == 1,
                "once genuinely stalled again, existing recovery still works");
    }
    latebrake::RivalRouteProgress crossing(4, 3);
    const auto gateInTraffic = crossing.ObserveVerifiedGate(
        50.0, 400.0, 0.1, true, true);
    Check(gateInTraffic.Advanced && !gateInTraffic.NeedsRecovery &&
            crossing.GetNextWaypoint() == 1,
            "a verified physical crossing is never lost to traffic deferral");
    latebrake::RivalRejoinPace rejoin;
    const latebrake::PilotCommand demand{1.0, -0.25, false, false};
    rejoin.OnRecoveryResult(false);
    Check(!rejoin.IsActive() && rejoin.Apply(demand, 0.1, true).Throttle == 1.0,
          "a failed recovery must not arm the rejoin throttle cap");
    rejoin.OnRecoveryResult(true);
    double previousThrottle = 0.0;
    for (int frame = 0; frame < 8; ++frame)
    {
        const auto out = rejoin.Apply(demand, 0.1, true);
        const double expected = 0.32 + 0.68 * (frame / 8.0);
        Check(std::abs(out.Throttle - expected) < 1.0e-9 &&
              out.Throttle > previousThrottle && !out.Brake && !out.Arrived &&
              out.Steering == demand.Steering,
              "verified Simulation rejoin ramps throttle over powered frames only");
        previousThrottle = out.Throttle;
    }
    Check(!rejoin.IsActive() && rejoin.Apply(demand, 0.1, true).Throttle == 1.0,
          "the cap expires after 0.8 seconds, without permanent pace loss");

    rejoin.OnRecoveryResult(true);
    rejoin.Apply(demand, 0.1, true);
    const latebrake::PilotCommand braking{0.0, 0.6, true, false};
    for (int frame = 0; frame < 20; ++frame)
    {
        const auto out = rejoin.Apply(braking, 0.1, true);
        Check(out.Brake && out.Throttle == 0.0 && out.Steering == braking.Steering,
              "the ramp never overrides existing traffic or corner brakes");
    }
    Check(rejoin.Apply(demand, 0.1, true).Throttle == 0.32,
          "braking must not pre-spend a later rejoin ramp");
    rejoin.Suspend();
    const auto corrupt = rejoin.Apply(demand,
        std::numeric_limits<double>::quiet_NaN(), true);
    Check(corrupt.Brake && corrupt.Throttle == 0.0 &&
          rejoin.Apply(demand, 0.1, true).Throttle == 0.32,
          "invalid time brakes and preserves a fresh conservative ramp");
    const latebrake::PilotCommand lowDemand{0.20, 0.3, false, false};
    Check(rejoin.Apply(lowDemand, 0.1, true).Throttle == 0.20,
          "rejoin never increases an upstream throttle limit");
    Check(rejoin.Apply(demand, 0.1, false).Throttle == demand.Throttle &&
          !rejoin.IsActive(), "Arcade ignores and clears the rejoin cap");
    rejoin.OnRecoveryResult(true);
    rejoin.Reset();
    Check(!rejoin.IsActive() &&
          rejoin.Apply(demand, 0.1, true).Throttle == 1.0,
          "a new race must not inherit post-placement pace state");

    // Use the existing geometric selector with actual world-domain points,
    // then replay what the Simulation actor passes to the attempt ledger.
    using latebrake::RecoveryObstacle;
    using latebrake::SingleRivalRecoveryStatus;
    const auto preferred = latebrake::RivalRecovery(0);
    const RecoveryObstacle distantHuman{
        true, latebrake::HumanGridSlot, 1,
        {latebrake::CircuitGate(2), 180.0}, 0.0, 0.0};
    const auto clearLanding = latebrake::SelectSingleRivalRecovery(0, distantHuman);
    Check(clearLanding.Safe() &&
          clearLanding.Status == SingleRivalRecoveryStatus::PrimaryClear &&
          clearLanding.Pose.Position.X == preferred.Position.X &&
          clearLanding.Pose.Position.Y == preferred.Position.Y,
          "clear measured player approach preserves the canonical landing pose");
    auto occupiedPrimary = distantHuman;
    occupiedPrimary.Pose = preferred;
    const auto offsetLanding = latebrake::SelectSingleRivalRecovery(0, occupiedPrimary);
    Check(offsetLanding.Safe() &&
          offsetLanding.Status == SingleRivalRecoveryStatus::LateralClear &&
          offsetLanding.Pose.Position.X == preferred.Position.X &&
          offsetLanding.Pose.Position.Y != preferred.Position.Y &&
          offsetLanding.Pose.HeadingDegrees == preferred.HeadingDegrees,
          "a blocked primary may only move laterally at the same route station");
    // A sweep starting at the center only reaches one side. Start at
    // +600 cm and cross to -600 cm during the 0.4-second forecast.
    auto crossingHuman = occupiedPrimary;
    crossingHuman.Pose.Position.Y += 600.0;
    Check(latebrake::SelectSingleRivalRecovery(0, crossingHuman).Status ==
              SingleRivalRecoveryStatus::PrimaryClear,
          "the same stationary pose leaves the center recovery clear");
    crossingHuman.VelocityY = -3000.0;
    for (const double offset : latebrake::SingleRivalRecoveryOffsetsCm)
    {
        latebrake::CircuitPose candidate{};
        Check(latebrake::TrySingleRivalRecoveryPose(0, offset, candidate) &&
              latebrake::PredictedRecoveryFootprintsOverlap(
                  candidate, crossingHuman.Pose, 0.0, crossingHuman.VelocityY),
              "the observed full-width sweep overlaps each recovery footprint");
    }
    const auto blockedLanding = latebrake::SelectSingleRivalRecovery(0, crossingHuman);
    Check(!blockedLanding.Safe() &&
          blockedLanding.Status == SingleRivalRecoveryStatus::AllCandidatesBlocked,
          "swept player motion blocks each otherwise paved recovery candidate");
    const auto unknownLanding = latebrake::SelectSingleRivalRecovery(0, {});
    Check(!unknownLanding.Safe() &&
          unknownLanding.Status == SingleRivalRecoveryStatus::UnknownHuman,
          "missing player cannot authorize a teleport to an apparently empty lane");

    for (const double speed : {0.0, 900.0})
    {
        RivalRouteProgress protectedRoute;
        for (const bool permission : {blockedLanding.Safe(), unknownLanding.Safe(),
                                      clearLanding.Safe()})
        {
            for (int frame = 0; frame < 79; ++frame)
            {
                Check(!protectedRoute.MayRequestRecoveryOnNextFrame(0.10),
                      "normal route frames should not call the occupancy selector");
                Check(!protectedRoute.ObserveVerifiedGate(
                    8000.0, speed, 0.10, false, false, permission).NeedsRecovery,
                    "no request before complete consecutive stall");
            }
            Check(protectedRoute.MayRequestRecoveryOnNextFrame(0.10) &&
                  !protectedRoute.MayRequestRecoveryOnNextFrame(0.11),
                  "imminence is accurate at the last bounded frame only");
            const auto outcome = protectedRoute.ObserveVerifiedGate(
                8000.0, speed, 0.10, false, false, permission);
            Check(outcome.NeedsRecovery == permission,
                  "only a qualified landing may create a recovery request");
            if (!permission)
            {
                Check(protectedRoute.GetRecoveryCount() == 0 &&
                      !protectedRoute.HasPendingRecovery() &&
                      !protectedRoute.ReportRecoveryResult(false),
                      "an occupancy deferral has no pending receipt or attempt count");
            }
            else
            {
                Check(protectedRoute.GetRecoveryCount() == 1 &&
                      protectedRoute.HasPendingRecovery() &&
                      protectedRoute.ReportRecoveryResult(false) &&
                      protectedRoute.GetFailedRecoveryCount() == 1,
                      "clear landing then engine failure still consumes exactly one audited attempt");
            }
        }
    }
    RivalRouteProgress gatePriority;
    const auto realGate = gatePriority.ObserveVerifiedGate(
        50.0, 800.0, 0.10, true, false, false);
    Check(realGate.Advanced && !realGate.NeedsRecovery &&
          gatePriority.GetNextWaypoint() == 1 && gatePriority.GetRecoveryCount() == 0,
          "unavailable recovery occupancy cannot override a verified gate crossing");
    return EXIT_SUCCESS;
}
