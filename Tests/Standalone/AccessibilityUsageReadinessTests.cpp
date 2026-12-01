#include "Accessibility/AccessibilityReview.h"
#include "Accessibility/ControlTelemetry.h"
#include "Accessibility/ControlUsageJournal.h"
#include "Accessibility/ControlReadiness.h"
#include "AccessibilityTestSupport.h"

using namespace latebrake::accessibility;
using namespace latebrake::accessibility::tests;

int main()
{
    ControlUsageJournal usage;
    for (int i = 0; i < 100; ++i)
    {
        const double magnitude = static_cast<double>(i % 10) / 10.0;
        Require(usage.Record({
            i % 2 == 0 ? ControlAction::Steer : ControlAction::Throttle,
            InputDeviceKind::Gamepad,
            static_cast<double>(i) * 0.01,
            magnitude,
            magnitude > 0.0,
        }), "usage event recorded");
    }
    auto usageSummary = usage.Summary();
    Require(usageSummary.totalEvents == 100, "usage event count");
    Require(usageSummary.deviceSamples[
        static_cast<std::size_t>(InputDeviceKind::Gamepad)] == 100,
        "gamepad usage count");
    Require(usageSummary.actions[
        static_cast<std::size_t>(ControlAction::Steer)].samples == 50,
        "steering usage count");
    Require(usageSummary.actions[
        static_cast<std::size_t>(ControlAction::Throttle)].samples == 50,
        "throttle usage count");
    Require(usageSummary.durationSeconds > 0.9, "usage duration");
    Require(!usage.Record({
        ControlAction::Brake,
        InputDeviceKind::Gamepad,
        0.1,
        1.0,
        true,
    }), "usage time regression rejected");

    for (std::size_t i = 0; i < ControlUsageJournal::Capacity + 100; ++i)
    {
        const double t = 2.0 + static_cast<double>(i) * 0.001;
        Require(usage.Record({
            ControlAction::Brake,
            InputDeviceKind::Gamepad,
            t,
            0.5,
            true,
        }), "usage wrap event");
    }
    Require(usage.Size() == ControlUsageJournal::Capacity, "usage ring bounded");
    Require(usage.TotalRecorded() ==
            100 + ControlUsageJournal::Capacity + 100,
            "usage total recorded retained");

    ControlTelemetryAccumulator telemetry;
    for (int i = 0; i < 120; ++i)
    {
        DriverCommand command;
        command.steering = (i % 20 - 10) / 10.0;
        command.throttle = static_cast<double>(i % 10) / 10.0;
        command.brake = static_cast<double>(i % 5) / 5.0;
        command.handbrake = i % 30 == 0;
        Require(telemetry.Observe({
            static_cast<double>(i) / 60.0,
            command,
            InputDeviceKind::Gamepad,
            i % 3 == 0,
            true,
        }), "telemetry frame");
    }
    const auto telemetrySummary = telemetry.Summary();
    Require(telemetrySummary.frames == 120, "telemetry frame count");
    Require(telemetrySummary.assistedFrames == 40, "assisted frame count");
    Require(telemetrySummary.durationSeconds > 1.9, "telemetry duration");
    Require(telemetrySummary.peakAbsoluteSteering <= 1.0,
            "steering peak bounded");
    Require(telemetrySummary.peakThrottle <= 1.0, "throttle peak bounded");
    Require(telemetrySummary.peakBrake <= 1.0, "brake peak bounded");

    ControlProfile profile = ProfileWithGamepadBindings();
    InputDeviceTracker tracker;
    tracker.Observe({100, InputDeviceKind::Gamepad, 1.0, 1.0, true});
    const auto capabilities = DefaultCapabilities(InputDeviceKind::Gamepad);
    auto readiness = EvaluateControlReadiness(profile, tracker, capabilities);
    Require(readiness.Ready(), "valid profile portable readiness");
    Require(readiness.FailedRequired() == 0, "no required readiness failures");

    InputLatencyTracker latency;
    DeadzoneAdvisor deadzone;
    for (int i = 0; i < 40; ++i)
    {
        const double t = static_cast<double>(i) * 0.02;
        latency.Observe({t, t + 0.01});
        deadzone.ObserveNeutral(0.02);
    }
    const auto* calibration = profile.Calibration(InputDeviceKind::Gamepad);
    Require(calibration != nullptr, "gamepad calibration exists");
    auto review = BuildAccessibilityReview(
        profile, tracker, capabilities, latency, deadzone, calibration->steering);
    Require(review.profileValid, "review profile valid");
    Require(review.readyForPortableUse, "review portable ready");
    Require(review.preferredDeviceConnected, "review preferred device connected");
    Require(review.diagnosticErrors == 0, "review no diagnostic errors");
    Require(review.latencyEvidenceAvailable, "review latency evidence");
    Require(review.inputP95Milliseconds >= 9.9, "review p95 latency");

    auto invalid = profile;
    invalid.bindings.RemoveAction(ControlAction::Brake);
    readiness = EvaluateControlReadiness(invalid, tracker, capabilities);
    Require(!readiness.Ready(), "missing brake fails readiness");

    return EXIT_SUCCESS;
}
