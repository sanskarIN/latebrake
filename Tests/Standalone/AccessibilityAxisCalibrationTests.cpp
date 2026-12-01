#include "Accessibility/AxisCalibration.h"
#include "AccessibilityTestSupport.h"

#include <cmath>
#include <limits>

using namespace latebrake::accessibility;
using namespace latebrake::accessibility::tests;

int main()
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    AxisCalibration calibration;
    Require(calibration.Valid(), "default calibration valid");
    Require(NormalizeRawAxis(-1.0, calibration) == -1.0, "minimum maps left");
    Require(NormalizeRawAxis(0.0, calibration) == 0.0, "center maps neutral");
    Require(NormalizeRawAxis(1.0, calibration) == 1.0, "maximum maps right");
    Require(NormalizeRawAxis(9.0, calibration) == 1.0, "high raw clamped");
    Require(NormalizeRawAxis(-9.0, calibration) == -1.0, "low raw clamped");
    Require(NormalizeRawAxis(nan, calibration) == 0.0, "nan raw neutral");

    calibration.inverted = true;
    Require(NormalizeRawAxis(0.5, calibration) < 0.0, "inversion applied");
    calibration.inverted = false;

    Require(ApplyDeadzone(0.02, 0.05, 0.02) == 0.0, "inside deadzone neutral");
    Require(ApplyDeadzone(-0.02, 0.05, 0.02) == 0.0, "negative deadzone neutral");
    Require(ApplyDeadzone(1.0, 0.05, 0.02) == 1.0, "positive edge reaches one");
    Require(ApplyDeadzone(-1.0, 0.05, 0.02) == -1.0, "negative edge reaches one");
    Require(ApplyDeadzone(0.5, 0.9, 0.2) == 0.0, "invalid deadzone fails neutral");

    Require(std::abs(ApplyResponseCurve(0.5, 2.0, 1.0) - 0.25) < 1e-12,
            "quadratic response");
    Require(std::abs(ApplyResponseCurve(-0.5, 2.0, 1.0) + 0.25) < 1e-12,
            "quadratic response sign");
    Require(ApplyResponseCurve(nan, 1.0, 1.0) == 0.0, "invalid curve input neutral");
    Require(ApplyResponseCurve(0.5, 0.0, 1.0) == 0.0, "invalid exponent neutral");

    calibration.innerDeadzone = 0.1;
    calibration.outerDeadzone = 0.05;
    calibration.exponent = 1.5;
    calibration.sensitivity = 1.25;
    Require(CalibratedAxis(0.0, calibration) == 0.0, "calibrated center neutral");
    Require(CalibratedAxis(0.8, calibration) > 0.0, "calibrated positive");
    Require(CalibratedAxis(-0.8, calibration) < 0.0, "calibrated negative");

    AxisSampleWindow window;
    for (int i = 0; i < 80; ++i)
    {
        Require(window.Push(static_cast<double>(i)), "sample accepted");
    }
    Require(window.count == AxisSampleWindow::Capacity, "window bounded");
    Require(window.Minimum() >= 16.0, "old samples evicted");
    Require(window.Maximum() == 79.0, "newest maximum retained");
    Require(!window.Push(nan), "nan sample rejected");
    window.Reset();
    Require(window.count == 0 && window.Mean() == 0.0, "window reset");

    AxisCalibrationSession session;
    for (int i = 0; i < 16; ++i)
    {
        Require(session.ObserveRest((i % 2 == 0 ? -1.0 : 1.0) * 0.002),
                "rest sample accepted");
    }
    for (int i = 0; i < 16; ++i)
    {
        const double t = static_cast<double>(i) / 15.0;
        Require(session.ObserveTravel(-0.95 + 1.9 * t), "travel sample accepted");
    }
    auto estimate = session.Estimate();
    Require(estimate.enoughSamples, "calibration enough samples");
    Require(estimate.centered, "calibration center inside range");
    Require(estimate.fullRangeObserved, "both directions observed");
    Require(estimate.calibration.Valid(), "estimated calibration valid");
    Require(estimate.calibration.innerDeadzone >= 0.04, "noise-aware deadzone");
    Require(session.RestSamples() == 16, "rest sample count");
    Require(session.TravelSamples() == 16, "travel sample count");

    AxisCalibrationSession oneSided;
    for (int i = 0; i < 10; ++i)
    {
        oneSided.ObserveRest(0.0);
    }
    for (int i = 0; i < 20; ++i)
    {
        oneSided.ObserveTravel(0.1 + 0.8 * static_cast<double>(i) / 19.0);
    }
    Require(!oneSided.Estimate().fullRangeObserved, "one-sided travel rejected");

    AxisFilterState filter;
    Require(FilterAxis(filter, 0.5, 0.016, 4.0, 8.0) == 0.5,
            "first filtered sample initializes");
    const double rising = FilterAxis(filter, 1.0, 0.1, 2.0, 5.0);
    Require(std::abs(rising - 0.7) < 1e-12, "rise rate bounded");
    const double falling = FilterAxis(filter, 0.0, 0.1, 2.0, 5.0);
    Require(std::abs(falling - 0.2) < 1e-12, "fall rate bounded");
    const double held = FilterAxis(filter, 1.0, 0.0, 2.0, 5.0);
    Require(std::abs(held - 0.2) < 1e-12, "zero delta holds state");
    Require(FilterAxis(filter, nan, 0.1, 2.0, 5.0) == 0.0, "nan resets filter");
    Require(!filter.initialized, "nan clears initialized flag");
    ResetAxisFilter(filter);
    Require(!filter.initialized && filter.output == 0.0, "explicit reset");

    AxisCalibration invalid = calibration;
    invalid.physicalMinimum = invalid.physicalMaximum;
    Require(!invalid.Valid(), "bad physical span invalid");
    Require(CalibratedAxis(0.5, invalid) == 0.0, "bad calibration neutral");

    return EXIT_SUCCESS;
}
