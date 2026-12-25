#include "Vehicles/LateralGripBudget.h"
#include "Vehicles/TransientLateralGrip.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
void Require(bool value, const char* message)
{
    if (!value)
    {
        std::cerr << "LateralGripBudget FAIL: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}
bool Near(double a, double b, double tolerance = 1.0e-6)
{
    return std::abs(a - b) <= tolerance;
}
}

int main()
{
    using namespace latebrake;
    static_assert(ArcadeCombinedGripBudget > ArcadeLateralAccelerationBudget);
    static_assert(HandbrakeLateralGripFraction > 0.0 &&
                  HandbrakeLateralGripFraction < 1.0);

    auto sample = [](double sideways, double rate = 8.5,
                     double grip = 1.0, double brake = 0.0,
                     bool arcade = true, bool handbrake = false,
                     double dt = 1.0/60.0)
    {
        return CalculateLateralGripForce({
            dt, sideways, 1100.0, rate, grip, brake, arcade, handbrake});
    };

    const auto stationary = sample(0.0);
    Require(stationary.Valid && stationary.RightForce == 0.0 &&
            stationary.AppliedLateralDeceleration == 0.0 &&
            !stationary.GripLimited,
            "zero measured lateral movement cannot invent a force");
    const auto ordinary = sample(50.0);
    Require(ordinary.Valid && ordinary.RightForce < 0.0 &&
            Near(ordinary.RequestedLateralDeceleration, 425.0) &&
            Near(ordinary.AppliedLateralDeceleration,
                 50.0 * -std::expm1(-8.5 / 60.0) * 60.0) &&
            !ordinary.GripLimited,
            "small lateral slip gets continuous bounded correction");
    const auto sliding = sample(3000.0);
    Require(sliding.Valid && sliding.GripLimited &&
            Near(sliding.AppliedLateralDeceleration,
                 ArcadeLateralAccelerationBudget) &&
            Near(sliding.RightForce, -1100.0 * ArcadeLateralAccelerationBudget),
            "hard drift cannot be erased by 8.5 times per second damping");
    Require(sliding.RequestedLateralDeceleration >
            sliding.AppliedLateralDeceleration * 10.0,
            "traction budget genuinely controls large slip correction");
    const auto reverseSide = sample(-3000.0);
    Require(reverseSide.Valid &&
            Near(reverseSide.RightForce, -sliding.RightForce) &&
            Near(reverseSide.AppliedLateralDeceleration,
                 sliding.AppliedLateralDeceleration),
            "opposite-direction slip must be corrected symmetrically");
    const auto wet = sample(3000.0, 8.5, 0.72);
    Require(wet.Valid && wet.GripLimited &&
            Near(wet.AppliedLateralDeceleration,
                 0.72 * ArcadeLateralAccelerationBudget),
            "confirmed offroad/worn tire/damage lower lateral force budget");
    const auto simulator = sample(3000.0, 4.25, 1.0, 0.0, false);
    Require(simulator.Valid && simulator.GripLimited &&
            Near(simulator.AppliedLateralDeceleration,
                 SimulationLateralAccelerationBudget),
            "simulation handling receives its own finite lateral budget");

    const auto handbrake = sample(3000.0, 1.8, 1.0, 470.0, true, true);
    Require(handbrake.Valid && handbrake.GripLimited &&
            handbrake.AppliedLateralDeceleration <
                sliding.AppliedLateralDeceleration * 0.5,
            "human handbrake unlocks prolonged physical slide");
    const auto braking = sample(3000.0, 8.5, 1.0, 900.0);
    Require(braking.Valid && braking.GripLimited &&
            braking.AppliedLateralDeceleration <=
                sliding.AppliedLateralDeceleration &&
            Near(braking.AppliedLateralDeceleration,
                 ArcadeLateralAccelerationBudget),
            "ordinary requested service braking shares available contact grip");
    const auto hardBraking = sample(3000.0, 8.5, 1.0, 1200.0);
    Require(hardBraking.Valid && hardBraking.GripLimited &&
            hardBraking.AppliedLateralDeceleration <
                sliding.AppliedLateralDeceleration &&
            Near(std::hypot(1200.0,
                hardBraking.AppliedLateralDeceleration),
                ArcadeCombinedGripBudget),
            "high brake demand leaves smaller friction-circle corner budget");
    const auto overBudget = sample(3000.0, 8.5, 1.0, 2000.0);
    Require(overBudget.Valid && overBudget.RightForce == 0.0 &&
            overBudget.GripLimited,
            "fully spent longitudinal allowance cannot create lateral grip");

    const auto creeping = sample(20.0, 8.5, 1.0, 0.0, true, false, 0.1);
    Require(creeping.Valid && Near(
        creeping.AppliedLateralDeceleration,
        20.0 * -std::expm1(-8.5 * 0.1) / 0.1) &&
        std::abs(creeping.RightForce) * 0.1 / 1100.0 < 20.0,
        "0.1s frame cannot flip sideways velocity through excess impulse");
    const auto strongCorrection = sample(20.0, 45.0, 1.0, 0.0, true, false, 0.1);
    Require(strongCorrection.Valid &&
            Near(strongCorrection.AppliedLateralDeceleration, 160.0),
            "an 80% per-frame reserve still limits exceptionally fast damping");

    // In the intended unsaturated and crossover cases, the capped
    // differential equation is a semigroup, unlike the old frame request.
    // The pointwise force cap and the 80% guard are intentionally unchanged.
    double maximumPartitionError = 0.0;
    for (int i = 0; i < 2400; ++i)
    {
        const double initial = 10.0 + (i % 240) * 1.75;
        const double rate = 3.0 + (i % 12) * 0.75;
        const double grip = 0.3 + (i % 10) * 0.07;
        const double brake = (i % 20) * 30.0;
        const bool arcade = i % 2 == 0;
        const bool useHandbrake = i % 7 == 0;
        const auto one = sample(initial, rate, grip, brake, arcade, useHandbrake, 0.1);
        double split = initial;
        for (const double dt : {0.013, 0.027, 0.041, 0.019})
        {
            const auto part = sample(split, rate, grip, brake, arcade, useHandbrake, dt);
            Require(part.Valid, "partitioned frame must stay qualified");
            split -= part.AppliedLateralDeceleration * dt;
        }
        const double expected = initial - one.AppliedLateralDeceleration * 0.1;
        maximumPartitionError = std::max(maximumPartitionError, std::abs(expected - split));
        Require(one.Valid && Near(expected, split, 1.0e-10),
                "qualifying split steps retain the same dissipative impulse");
    }
    // The 200 cm/s sample begins above the cap and crosses below it in 0.1 s.
    const double threshold = ArcadeLateralAccelerationBudget / 8.5;
    const double cappedTime = (200.0 - threshold) / ArcadeLateralAccelerationBudget;
    const double analyticTail = threshold * std::exp(-8.5 * (0.1 - cappedTime));
    const auto crossover = sample(200.0, 8.5, 1.0, 0.0, true, false, 0.1);
    Require(crossover.Valid &&
            Near(200.0 - crossover.AppliedLateralDeceleration * 0.1, analyticTail),
            "a step crossing the cap uses the exact exponential tail");

    const auto tinyStep = sample(50.0, 8.5, 1.0, 0.0, true, false, 1.0e-20);
    Require(tinyStep.Valid && Near(tinyStep.AppliedLateralDeceleration, 425.0),
            "expm1 preserves real force at a very small timestep");

    const auto nonfinite = std::numeric_limits<double>::quiet_NaN();
    Require(!sample(nonfinite).Valid &&
            !sample(1000.0, nonfinite).Valid &&
            !sample(1000.0, 8.5, nonfinite).Valid &&
            !sample(1000.0, 8.5, 1.0, nonfinite).Valid &&
            !sample(1000.0, 8.5, 1.0, 0.0, true, false, 0.5).Valid &&
            !sample(16000.0).Valid &&
            !CalculateLateralGripForce({
                0.016, 1000.0, 0.0, 8.5, 1.0, 0.0, true, false}).Valid,
            "corrupted speed/rate/mass/grip/hitch cannot authorize force");

    for (int i = 0; i < 20000; ++i)
    {
        const double side = (i % 29999) - 15000.0;
        const double grip = 0.25 + (i % 200) / 100.0;
        const double rate = (i % 450) / 10.0;
        const double brake = (i % 150) * 20.0;
        const double dt = 0.01 * (1 + i % 10);
        const auto q = sample(side, rate, grip, brake,
                              i % 2 == 0, i % 3 == 0, dt);
        Require(q.Valid && std::isfinite(q.RightForce) &&
                std::isfinite(q.AvailableLateralDeceleration) &&
                q.AppliedLateralDeceleration >= 0.0 &&
                q.AppliedLateralDeceleration <=
                    q.AvailableLateralDeceleration + 1.0e-8 &&
                q.AppliedLateralDeceleration * dt <=
                    0.8 * std::abs(side) + 1.0e-6,
                "20k variable frame/slip/grip/brake samples remain bounded");
        if (side > 0.0) Require(q.RightForce <= 0.0,
            "rightward slip never receives rightward fake propulsion");
        if (side < 0.0) Require(q.RightForce >= 0.0,
            "leftward slip never receives leftward fake propulsion");
    }

    // The optional response consumes the already admitted force. Use a
    // fixed capped demand as a control so timestep changes exercise only
    // the transient, not a changing chassis or the steady solver itself.
    auto request = [&](double dt = 1.0/60.0, double speed = 2400.0,
                       double slip = 1800.0, double friction = 1.0,
                       double brake = 0.0, bool handbrake = false)
    {
        return TransientLateralGripSample{
            dt, speed, slip, sample(slip, 8.5, friction, brake,
                                    false, handbrake, dt),
            true, true, handbrake};
    };

    const auto firstFrame = request();
    TransientLateralGrip response;
    const auto initial = response.Observe(firstFrame);
    const double lambda = 2400.0 / LateralRelaxationLengthCm;
    const double targetForce = firstFrame.SteadyGrip.RightForce;
    const double h = lambda * firstFrame.DeltaSeconds;
    const double ratio = 1.0 - (1.0 - std::exp(-h)) / h;
    Require(initial.Valid && initial.RelaxationApplied &&
            Near(initial.RightForce, targetForce * ratio, 1.0e-8),
            "first qualified frame follows the analytical mean ramp");
    double previous = std::abs(initial.RightForce);
    for (int i = 0; i < 45; ++i)
    {
        const double magnitude = std::abs(response.Observe(firstFrame).RightForce);
        Require(magnitude >= previous - 1.0e-8 && magnitude <= std::abs(targetForce),
                "steady transient approaches but never exceeds existing demand");
        previous = magnitude;
    }
    Require(Near(previous, std::abs(targetForce), 1.0),
            "response reaches the previous sustained-slip force");

    const double duration = 0.4;
    const double analyticalImpulse = targetForce *
        (duration - (1.0 - std::exp(-lambda * duration)) / lambda);
    for (const int hz : {60, 120, 240})
    {
        TransientLateralGrip rateTest;
        double impulse = 0.0;
        const double dt = 1.0 / hz;
        for (int i = 0; i < hz * duration; ++i)
        {
            const auto frame = rateTest.Observe(request(dt));
            Require(frame.Valid && frame.RelaxationApplied,
                    "each fixed-demand frame was admitted at tested cadence");
            impulse += frame.RightForce * dt;
        }
        Require(Near(impulse, analyticalImpulse, 1.0e-8),
                "60/120/240 Hz integrate the same fixed-demand transient");
    }

    // Quadrature with velocity-dependent distance is only exact between
    // events for a fixed measured demand. Rebase a strong reduction, then
    // require the return to strong grip to rebuild from the lower state.
    const auto wetBrake = request(1.0/60.0, 2400.0, 1800.0, .53, 550.0);
    const auto restricted = response.Observe(wetBrake);
    Require(restricted.Valid &&
            Near(restricted.RightForce, wetBrake.SteadyGrip.RightForce, 1.0e-8) &&
            std::abs(restricted.RightForce) < previous,
            "current wet/braking cap takes effect without stored-force overshoot");
    const auto restored = response.Observe(firstFrame);
    Require(std::abs(restored.RightForce) < 0.8 * std::abs(targetForce),
            "old high-grip surplus is not reused after grip returns");

    const auto negativeSlip = request(1.0/60.0, 2400.0, -1800.0);
    auto restart = response.Observe(negativeSlip);
    Require(restart.Valid && Near(restart.RightForce, -initial.RightForce, 1.0e-8),
            "slip reversal resets memory and still opposes the new slip");
    for (int i = 0; i < 30; ++i)
        (void)response.Observe(negativeSlip);
    const auto reverseGear = request(1.0/60.0, -2400.0, -1800.0);
    restart = response.Observe(reverseGear);
    Require(restart.Valid && Near(restart.RightForce, -initial.RightForce, 1.0e-8),
            "travel-direction reversal resets instead of reusing stored magnitude");

    const auto lowSpeed = request(1.0/60.0, 300.0, 15.0);
    const auto low = response.Observe(lowSpeed);
    Require(low.Valid && !low.RelaxationApplied &&
            low.RightForce == lowSpeed.SteadyGrip.RightForce,
            "maneuvering below the threshold retains previous damping exactly");
    const auto nearThreshold = request(1.0/60.0, 450.001, 15.0);
    const auto blended = response.Observe(nearThreshold);
    const double nearTarget = std::abs(nearThreshold.SteadyGrip.RightForce);
    // The smoothstep deviation scales with force, not a fixed force tolerance.
    const double nearProgress =
        (nearThreshold.ForwardCmPerSecond - LateralRelaxationMinimumSpeedCmPerSecond) /
        (LateralRelaxationFullSpeedCmPerSecond - LateralRelaxationMinimumSpeedCmPerSecond);
    const double nearBlend = nearProgress * nearProgress * (3.0 - 2.0 * nearProgress);
    const double nearDeviation = nearTarget - std::abs(blended.RightForce);
    Require(blended.Valid && blended.RelaxationApplied &&
            std::signbit(blended.RightForce) == std::signbit(nearThreshold.SteadyGrip.RightForce) &&
            nearDeviation > 0.0 &&
            nearDeviation <= nearTarget * (nearBlend + 4.0e-16),
            "walking-speed threshold attenuates by at most the smooth blend");
    const auto midpoint = request(1.0/60.0, 725.0, 15.0);
    TransientLateralGrip midpointResponse;
    const auto mid = midpointResponse.Observe(midpoint);
    const double midStep = 725.0 * midpoint.DeltaSeconds / LateralRelaxationLengthCm;
    const double midMean = 1.0 + std::expm1(-midStep) / midStep;
    Require(mid.Valid && mid.RelaxationApplied &&
            Near(mid.RightForce, midpoint.SteadyGrip.RightForce * (0.5 + 0.5 * midMean), 1.0e-8),
            "halfway speed blends steady and transient force equally");
    const auto transientHandbrake = request(1.0/60.0, 2400.0, 1800.0, 1.0, 0.0, true);
    const auto slide = response.Observe(transientHandbrake);
    Require(slide.Valid && !slide.RelaxationApplied &&
            slide.RightForce == transientHandbrake.SteadyGrip.RightForce,
            "handbrake retains existing slide dynamics");

    auto air = firstFrame;
    air.HasDriveContact = false;
    for (int i = 0; i < 20; ++i)
        (void)response.Observe(firstFrame);
    const auto noContact = response.Observe(air);
    Require(noContact.Valid && noContact.RightForce == 0.0,
            "no contact emits no auxiliary force");
    Require(Near(response.Observe(firstFrame).RightForce, initial.RightForce, 1.0e-8),
            "recontact starts from zero transient memory");
    auto invalid = firstFrame;
    invalid.DeltaSeconds = 0.11;
    Require(!response.Observe(invalid).Valid,
            "a hitch cannot advance the grip state");
    Require(Near(response.Observe(firstFrame).RightForce, initial.RightForce, 1.0e-8),
            "first valid frame after hitch is a fresh transient");
    invalid = firstFrame;
    invalid.ForwardCmPerSecond = nonfinite;
    Require(!response.Observe(invalid).Valid, "nonfinite longitudinal sample is invalid");
    invalid = firstFrame;
    invalid.SteadyGrip.RightForce *= -1.0;
    Require(!response.Observe(invalid).Valid, "same-direction force is rejected");
    invalid = firstFrame;
    invalid.SteadyGrip.RightForce = nonfinite;
    Require(!response.Observe(invalid).Valid, "nonfinite force cannot reach the chassis");

    auto arcade = firstFrame;
    arcade.SimulationInspired = false;
    const auto bypass = response.Observe(arcade);
    Require(bypass.Valid && !bypass.RelaxationApplied &&
            bypass.RightForce == firstFrame.SteadyGrip.RightForce,
            "Arcade has exactly its legacy force target");
    const auto tiny = response.Observe(request(1.0e-18));
    Require(tiny.Valid && tiny.RelaxationApplied && tiny.RightForce < 0.0 &&
            std::abs(tiny.RightForce) < 1.0e-8,
            "tiny initial response is nonzero without cancellation");
    response.Suspend();

    for (int i = 1; i <= 480; ++i)
    {
        const double dt = 1.0 / (60.0 * (1 + i % 4));
        const double forward = (i % 2 ? -1.0 : 1.0) * (550.0 + 10.0*i);
        const double slip = -550.0 + (i % 111)*10.0;
        const double grip = .7 + (i % 6)*.07;
        const double frameBrake = (i % 15)*65.0;
        const auto frame = request(dt, forward, slip, grip, frameBrake);
        const auto out = response.Observe(frame);
        Require(out.Valid && std::isfinite(out.RightForce),
                "variable trajectory remains finite and admitted");
        Require(out.RightForce * slip <= 0.0 &&
                std::abs(out.RightForce) <= std::abs(frame.SteadyGrip.RightForce),
                "transient cannot add lateral energy or breach the current budget");
        Require(std::abs(out.RightForce) * dt / 1100.0 <= 0.8 * std::abs(slip) + 1.0e-10,
                "transient inherits the entry solver's anti-reversal cap");
    }

    std::cout << "Lateral friction-circle budget validated; 2400 partition cases, "
              << "maximum terminal slip error " << maximumPartitionError << " cm/s.\n";
    return EXIT_SUCCESS;
}
