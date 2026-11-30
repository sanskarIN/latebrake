#include "Accessibility/AdaptiveDeadzoneAdvisor.h"
#include "Accessibility/HapticBudget.h"
#include "Accessibility/InputHealth.h"
#include "Accessibility/InputLatency.h"
#include "AccessibilityTestSupport.h"

#include <cmath>
#include <limits>

using namespace latebrake::accessibility;
using namespace latebrake::accessibility::tests;

int main()
{
    SignalHealthMonitor health;
    const auto axis = GamepadAxis(1);
    auto report = health.Observe({axis, 0.0, false, 0.0});
    Require(report.Healthy(), "initial axis health");
    for (int i = 1; i <= 30; ++i)
    {
        report = health.Observe({
            axis,
            0.1,
            false,
            static_cast<double>(i) * 0.05,
        });
    }
    Require(report.issue == InputHealthIssue::AxisDrift,
            "persistent neutral offset diagnosed as drift");
    Require(report.warning, "drift is warning");
    Require(health.NeutralSamples() >= 24, "neutral evidence accumulated");

    health.Reset();
    health.Observe({axis, 0.95, false, 0.0});
    report = health.Observe({axis, 0.95, false, 4.1});
    Require(report.issue == InputHealthIssue::AxisStuck,
            "high stable axis diagnosed stuck");

    health.Reset();
    health.Observe({axis, 0.0, false, 0.0});
    for (int i = 1; i <= 14; ++i)
    {
        const double value = i % 2 == 0 ? -0.5 : 0.5;
        report = health.Observe({
            axis,
            value,
            false,
            static_cast<double>(i) * 0.04,
        });
    }
    Require(report.issue == InputHealthIssue::AxisChatter,
            "rapid axis alternation diagnosed chatter");

    const SignalId button = GamepadButton(4);
    health.Reset();
    health.Observe({button, 1.0, true, 0.0});
    report = health.Observe({button, 1.0, true, 6.1});
    Require(report.issue == InputHealthIssue::ButtonStuck,
            "long held button diagnosed stuck");

    health.Reset();
    health.Observe({button, 0.0, false, 0.0});
    for (int i = 1; i <= 10; ++i)
    {
        const bool pressed = i % 2 != 0;
        report = health.Observe({
            button,
            pressed ? 1.0 : 0.0,
            pressed,
            static_cast<double>(i) * 0.05,
        });
    }
    Require(report.issue == InputHealthIssue::ButtonChatter,
            "rapid button transitions diagnosed chatter");

    report = health.Observe({
        button,
        0.0,
        false,
        std::numeric_limits<double>::quiet_NaN(),
    });
    Require(report.issue == InputHealthIssue::InvalidSample,
            "invalid health sample diagnosed");

    DeadzoneAdvisor advisor;
    AxisCalibration calibration;
    calibration.innerDeadzone = 0.03;
    for (int i = 0; i < 64; ++i)
    {
        const double value = 0.07 + 0.01 * static_cast<double>(i % 3);
        Require(advisor.ObserveNeutral(value), "deadzone sample accepted");
    }
    auto advice = advisor.Advise(calibration);
    Require(advice.enoughEvidence, "deadzone evidence sufficient");
    Require(advice.increaseRecommended, "drift recommends increased deadzone");
    Require(advice.recommendedDeadzone > calibration.innerDeadzone,
            "recommended deadzone larger");
    auto unchanged = advisor.ApplyAdvice(calibration, advice, false);
    Require(unchanged.innerDeadzone == calibration.innerDeadzone,
            "deadzone never changes without user confirmation");
    auto applied = advisor.ApplyAdvice(calibration, advice, true);
    Require(applied.innerDeadzone == advice.recommendedDeadzone,
            "confirmed deadzone applied");
    Require(applied.Valid(), "applied calibration remains valid");

    DeadzoneAdvisor quiet;
    calibration.innerDeadzone = 0.15;
    for (int i = 0; i < 64; ++i)
    {
        quiet.ObserveNeutral(0.01 + 0.002 * static_cast<double>(i % 2));
    }
    advice = quiet.Advise(calibration);
    Require(advice.decreaseRecommended, "quiet axis can recommend smaller deadzone");

    HapticBudgetState hapticState;
    HapticOutput demand{0.8, 0.8, 0.8, true};
    auto budgeted = ApplyHapticBudget(hapticState, demand, 0.016);
    Require(budgeted.active, "budgeted haptics active");
    Require(budgeted.impact == 0.8, "impact remains immediate");
    Require(budgeted.engine + budgeted.road <= 0.2 + 1e-12,
            "non-impact channels respect remaining budget");
    const auto previousEngine = budgeted.engine;
    demand = {1.0, 0.0, 0.0, true};
    budgeted = ApplyHapticBudget(hapticState, demand, 0.01);
    Require(budgeted.engine <= previousEngine + 0.05 + 1e-12,
            "haptic rise slew bounded");
    ResetHapticBudget(hapticState);
    Require(!hapticState.initialized, "haptic budget reset");

    InputLatencyTracker latency;
    for (int i = 0; i < 60; ++i)
    {
        const double start = static_cast<double>(i) * 0.016;
        const double delay = 0.005 + 0.0001 * static_cast<double>(i);
        Require(latency.Observe({start, start + delay}), "latency sample accepted");
    }
    const auto summary = latency.Summary();
    Require(summary.samples == 60, "latency sample count");
    Require(summary.enoughEvidence, "latency evidence threshold");
    Require(summary.minimumMilliseconds >= 5.0 - 1e-9, "latency minimum");
    Require(summary.maximumMilliseconds > summary.minimumMilliseconds,
            "latency range");
    Require(summary.p95Milliseconds >= summary.meanMilliseconds,
            "p95 at or above mean for increasing sample set");
    Require(!latency.Observe({2.0, 1.0}), "negative latency rejected");
    Require(!latency.Observe({0.0, 2.0}), "one-second cap enforced");

    return EXIT_SUCCESS;
}
