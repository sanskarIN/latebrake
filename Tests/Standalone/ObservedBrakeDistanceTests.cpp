#include "Racing/ObservedBrakeDistance.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
void Check(bool value, const char* reason)
{
    if (!value)
    {
        std::cerr << "ObservedBrakeDistance FAIL: " << reason << '\n';
        std::exit(EXIT_FAILURE);
    }
}
bool Near(double a, double b, double tolerance = 1e-7)
{
    return std::abs(a - b) < tolerance;
}
latebrake::BrakeDistanceSample Sample(
    double dt, double speed, double forward, bool braking = true)
{
    return {dt, speed, forward, braking};
}
void Confirm(latebrake::ObservedBrakeDistance& meter)
{
    Check(!meter.Observe(Sample(0.05, 2000.0, 2000.0)) &&
          !meter.HasLiveEstimate(), "one speed does not prove deceleration");
    Check(meter.Observe(Sample(0.05, 1970.0, 1970.0)) &&
          !meter.HasLiveEstimate(), "one pair is not enough");
    Check(meter.Observe(Sample(0.05, 1940.0, 1940.0)) &&
          !meter.HasLiveEstimate(), "two pairs are not enough");
    Check(meter.Observe(Sample(0.05, 1910.0, 1910.0)) &&
          meter.HasLiveEstimate(), "three sustained braking pairs qualify");
}
}

int main()
{
    using latebrake::ObservedBrakeDistance;
    ObservedBrakeDistance meter;
    Check(!meter.HasLiveEstimate() && Near(meter.GetDistanceMeters(), 0.0) &&
          Near(meter.GetObservedDecelerationMetersPerSecondSquared(), 0.0),
          "fresh meter exposes no invented braking information");

    Confirm(meter);
    const double expected = 0.01 * 1910.0 * 1910.0 / (2.0 * 600.0);
    Check(Near(meter.GetDistanceMeters(), expected) &&
          Near(meter.GetObservedDecelerationMetersPerSecondSquared(), 6.0) &&
          meter.GetConsecutivePairs() == 3,
          "distance uses actual speed derivative and correct cm-to-m units");
    Check(!meter.Observe(Sample(0.05, 1880.0, 1880.0, false)) &&
          !meter.HasLiveEstimate() && Near(meter.GetDistanceMeters(), 0.0),
          "released brake immediately hides prior estimate");

    meter.Reset();
    Confirm(meter);
    Check(!meter.Observe(Sample(0.05, 1920.0, -100.0)) &&
          !meter.HasLiveEstimate(), "reverse vehicle motion is rejected");
    Confirm(meter);
    Check(!meter.Observe(Sample(0.05, 1880.0, 950.0)) &&
          !meter.HasLiveEstimate(), "sideways drift cannot fake longitudinal stop");
    Confirm(meter);
    Check(!meter.Observe(Sample(0.05, 1880.0, 2000.0)) &&
          !meter.HasLiveEstimate(), "forward projection exceeding planar speed rejected");
    Confirm(meter);
    Check(!meter.Observe(Sample(0.05, 2000.0, 2000.0)) &&
          !meter.HasLiveEstimate(), "acceleration while braking hides estimate");

    Confirm(meter);
    meter.Suspend();
    Check(!meter.HasLiveEstimate() && meter.GetConsecutivePairs() == 0,
          "pause and focus interruptions discard all previous samples");
    Confirm(meter);
    Check(!meter.Observe(Sample(0.05, 900.0, 900.0)) &&
          !meter.HasLiveEstimate(), "collision-like deceleration spikes rejected");

    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    const latebrake::BrakeDistanceSample invalid[] = {
        Sample(0.0, 1900.0, 1900.0),
        Sample(-0.01, 1900.0, 1900.0),
        Sample(0.0001, 1900.0, 1900.0),
        Sample(0.251, 1900.0, 1900.0),
        Sample(nan, 1900.0, 1900.0),
        Sample(0.05, nan, 1900.0),
        Sample(0.05, inf, 1900.0),
        Sample(0.05, 1900.0, inf),
        Sample(0.05, 1900.0, nan),
        Sample(0.05, 10500.0, 10500.0),
        Sample(0.05, 899.0, 899.0),
    };
    for (const auto& bad : invalid)
    {
        meter.Reset();
        Confirm(meter);
        Check(!meter.Observe(bad) && !meter.HasLiveEstimate() &&
              Near(meter.GetDistanceMeters(), 0.0),
              "invalid physics input must fail closed");
    }

    meter.Reset();
    Check(!meter.Observe(Sample(0.02, 1500.0, 1500.0)),
          "baseline accepted without a fabricated pair");
    // Tiny deceleration should never yield a misleading huge stop estimate.
    for (int i = 1; i < 100; ++i)
    {
        Check(!meter.Observe(Sample(0.02, 1500.0 - i * 0.5,
                                    1500.0 - i * 0.5)),
              "low deceleration does not become trusted");
    }


    using latebrake::BrakeProjectionEvidence;
    const auto advance = [](ObservedBrakeDistance& observed, double& speed,
                            double rate, double dt)
    {
        speed -= rate * dt;
        return observed.Observe(Sample(dt, speed, speed));
    };

    // Different frame partitions see the same piecewise-constant
    // deceleration inputs. Their projected rate must agree with the
    // exact reference, but this is not a cross-rate Chaos replay.
    double matchedRate = 0.0;
    double matchedDistance = 0.0;
    for (int hz : {60, 120, 240})
    {
        const double dt = 1.0 / hz;
        ObservedBrakeDistance response;
        double speed = 4000.0;
        Check(!response.Observe(Sample(dt, speed, speed)) &&
              response.GetEvidence() == BrakeProjectionEvidence::AwaitingStableRate,
              "a baseline cannot be a live stopping estimate");
        for (int i = 0; i < hz / 2; ++i)
            Check(advance(response, speed, 800.0, dt),
                  "stable original brake samples accepted");
        Check(response.HasLiveEstimate() &&
              response.GetEvidence() == BrakeProjectionEvidence::Available,
              "stable in-game rate becomes available");
        // A small, sustained change still describes the current rate.
        for (int i = 0; i < hz / 4; ++i)
            Check(advance(response, speed, 925.0, dt),
                  "moderate valid change remains an observation");
        const double expectedRate = 925.0 + (800.0 - 925.0) *
            std::exp(-.25 / ObservedBrakeDistance::SmoothingSeconds);
        Check(response.HasLiveEstimate() &&
              Near(response.GetObservedDecelerationMetersPerSecondSquared(),
                   expectedRate * .01, 1.0e-9),
              "time-aware update matches continuous step response");
        const double expectedDistance = .01 * speed * speed / (2.0 * expectedRate);
        Check(Near(response.GetDistanceMeters(), expectedDistance, 1.0e-8),
              "projection uses the same analytic state and current sampled speed");
        if (hz == 60)
        {
            matchedRate = response.GetObservedDecelerationMetersPerSecondSquared();
            matchedDistance = response.GetDistanceMeters();
        }
        else
        {
            Check(Near(response.GetObservedDecelerationMetersPerSecondSquared(), matchedRate) &&
                  Near(response.GetDistanceMeters(), matchedDistance),
                  "matched rate profile agrees at 60, 120 and 240 Hz");
        }
    }

    ObservedBrakeDistance transitions;
    const double dt = .02;
    double current = 4300.0;
    (void)transitions.Observe(Sample(dt, current, current));
    for (int i = 0; i < 25; ++i)
        Check(advance(transitions, current, 650.0, dt), "stable braking phase");
    Check(transitions.HasLiveEstimate(), "steady fixture has a live estimate");
    Check(advance(transitions, current, 1500.0, dt) &&
          transitions.GetEvidence() == BrakeProjectionEvidence::RateChanging &&
          !transitions.HasLiveEstimate() && transitions.GetDistanceMeters() == 0.0,
          "plausible abrupt rate change revokes stale stopping distance immediately");
    for (int i = 0; i < 5; ++i)
    {
        Check(advance(transitions, current, 1500.0, dt) && !transitions.HasLiveEstimate(),
              "brief new regime cannot immediately reacquire confidence");
    }
    for (int i = 0; i < 42; ++i)
        Check(advance(transitions, current, 1500.0, dt),
              "plausible stable new rate remains an accepted observation");
    Check(transitions.HasLiveEstimate() &&
          transitions.GetObservedDecelerationMetersPerSecondSquared() > 14.8,
          "new prediction requires fresh steady observations after the change");
    Check(!transitions.Observe(Sample(.02, current, current, false)) &&
          transitions.GetEvidence() == BrakeProjectionEvidence::NoContinuousSample,
          "brake release clears all prediction history and status");

    // Alternating individually valid rates were formerly summarized with
    // one persuasive number. Time-weighted variance now withholds it.
    ObservedBrakeDistance alternating;
    current = 6100.0;
    (void)alternating.Observe(Sample(dt, current, current));
    for (int i = 0; i < 100; ++i)
    {
        Check(advance(alternating, current, i % 2 ? 1250.0 : 520.0, dt),
            "variable individual braking samples stay physically plausible");
        if (i >= 12)
        {
            Check(!alternating.HasLiveEstimate() &&
                alternating.GetEvidence() == BrakeProjectionEvidence::RateChanging &&
                alternating.GetDistanceMeters() == 0.0,
                "repeated high variation cannot masquerade as a steady projection");
        }
    }

    // A small newly observed drop shouldn't resurrect the older result
    // after a genuine discontinuity even when both runs are internally stable.
    transitions.Reset();
    current = 2300.0;
    (void)transitions.Observe(Sample(.05, current, current));
    for (int i = 0; i < 4; ++i)
        (void)advance(transitions, current, 430.0, .05);
    Check(transitions.HasLiveEstimate(), "pre-gap stable evidence");
    const double unobserved = current - 60.0;
    Check(!transitions.Observe(Sample(.3, unobserved, unobserved)) &&
          transitions.GetConsecutivePairs() == 0 && !transitions.HasLiveEstimate(),
          "dropped interval cannot be represented as qualified deceleration");
    (void)transitions.Observe(Sample(.05, unobserved, unobserved));
    current = unobserved;
    (void)advance(transitions, current, 430.0, .05);
    Check(!transitions.HasLiveEstimate() &&
          transitions.GetEvidence() == BrakeProjectionEvidence::AwaitingStableRate,
          "only measured pairs after the reset count toward reacquisition");

    // Stress constant-rate braking within the plausible source bounds.
    // Each race segment starts with a fresh sample following a reset.
    for (int run = 0; run < 5000; ++run)
    {
        meter.Reset();
        Confirm(meter);
        Check(std::isfinite(meter.GetDistanceMeters()) &&
              meter.GetDistanceMeters() >= 0.0 &&
              meter.GetDistanceMeters() <=
                  ObservedBrakeDistance::MaxAdvisoryDistanceMeters,
              "long repeated sessions remain bounded and allocation-free");
    }

    meter.Reset();
    Check(!meter.HasLiveEstimate() && meter.GetConsecutivePairs() == 0,
          "restart clears unpersisted braking estimate");
    std::cout << "Observed braking distance policy passed (source only).\n";
    return EXIT_SUCCESS;
}
