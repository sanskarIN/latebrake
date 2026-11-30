#include "Input/AxisCalibration.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;

void Require(bool value, const char* message)
{
    if (!value)
    {
        std::cerr << "InputAxisCalibration: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void SteeringCalibration()
{
    AxisCalibration calibration;
    Require(calibration.Valid(), "default calibration");
    auto sample = ApplyAxisCalibration(0.0, calibration);
    Require(sample.Valid && sample.InDeadzone && sample.Value == 0.0,
            "center neutral");

    sample = ApplyAxisCalibration(1.0, calibration);
    Require(sample.Valid && sample.Saturated && sample.Value == 1.0,
            "positive endpoint");
    sample = ApplyAxisCalibration(-1.0, calibration);
    Require(sample.Valid && sample.Saturated && sample.Value == -1.0,
            "negative endpoint");

    calibration.Invert = true;
    sample = ApplyAxisCalibration(1.0, calibration);
    Require(sample.Valid && sample.Value == -1.0, "inverted endpoint");

    calibration.Invert = false;
    calibration.Exponent = 2.0;
    const auto curved = ApplyAxisCalibration(0.50, calibration);
    calibration.Exponent = 1.0;
    const auto linear = ApplyAxisCalibration(0.50, calibration);
    Require(curved.Valid && linear.Valid &&
            std::abs(curved.Value) < std::abs(linear.Value),
            "quadratic response softer mid travel");

    Require(!ApplyAxisCalibration(
                std::numeric_limits<double>::quiet_NaN(), calibration).Valid,
            "nan raw denied");
    AxisCalibration bad = calibration;
    bad.InnerDeadzone = 0.9;
    Require(!bad.Valid(), "oversized deadzone invalid");
}

void TriggerCalibrationBehavior()
{
    TriggerCalibration trigger;
    Require(trigger.Valid(), "default trigger");
    auto sample = ApplyTriggerCalibration(0.0, trigger);
    Require(sample.Valid && sample.Value == 0.0, "trigger rest");
    sample = ApplyTriggerCalibration(1.0, trigger);
    Require(sample.Valid && sample.Value == 1.0 && sample.Saturated,
            "trigger full");

    TriggerCalibration signedAxis;
    signedAxis.Rest = -1.0;
    signedAxis.Full = 1.0;
    signedAxis.Deadzone = 0.05;
    sample = ApplyTriggerCalibration(-1.0, signedAxis);
    Require(sample.Valid && sample.Value == 0.0, "signed trigger rest");
    sample = ApplyTriggerCalibration(1.0, signedAxis);
    Require(sample.Valid && sample.Value == 1.0, "signed trigger full");

    signedAxis.Invert = true;
    sample = ApplyTriggerCalibration(-1.0, signedAxis);
    Require(sample.Valid && sample.Value == 1.0,
            "inverted signed trigger");

    signedAxis.Full = signedAxis.Rest;
    Require(!signedAxis.Valid(), "zero span invalid");
}

void CenterEstimator()
{
    AxisCenterEstimator estimator;
    AxisCalibration calibration;
    for (std::size_t i = 0; i < AxisCenterEstimator::RequiredSamples; ++i)
    {
        const double jitter =
            (static_cast<int>(i % 5) - 2) * 0.002;
        Require(estimator.ObserveReleasedSample(0.035 + jitter),
                "released sample accepted");
    }
    Require(estimator.Ready(), "stable center ready");
    Require(estimator.Apply(calibration), "center applied");
    Require(std::abs(calibration.Center - 0.035) < 0.003,
            "estimated center");

    estimator.Reset();
    Require(!estimator.ObserveReleasedSample(0.8),
            "large movement rejected");
    Require(estimator.RejectedSamples() == 1, "reject counted");

    estimator.Reset();
    for (std::size_t i = 0; i < AxisCenterEstimator::RequiredSamples; ++i)
    {
        const double sample = (i % 2 == 0) ? -0.05 : 0.05;
        Require(estimator.ObserveReleasedSample(sample),
                "bounded unstable sample stored");
    }
    Require(!estimator.Ready(), "unstable center not ready");
}

void MonotonicSweep()
{
    AxisCalibration calibration;
    calibration.InnerDeadzone = 0.04;
    calibration.OuterDeadzone = 0.03;
    calibration.Exponent = 1.4;

    double previous = 0.0;
    for (int i = 0; i <= 1000; ++i)
    {
        const double raw = static_cast<double>(i) / 1000.0;
        const auto sample = ApplyAxisCalibration(raw, calibration);
        Require(sample.Valid, "sweep valid");
        Require(sample.Value + 1.0e-12 >= previous,
                "positive response monotonic");
        Require(sample.Value >= 0.0 && sample.Value <= 1.0,
                "positive response bounded");
        previous = sample.Value;
    }
}
} // namespace

int main()
{
    SteeringCalibration();
    TriggerCalibrationBehavior();
    CenterEstimator();
    MonotonicSweep();
    std::cout << "Axis calibration tests passed.\n";
    return EXIT_SUCCESS;
}
