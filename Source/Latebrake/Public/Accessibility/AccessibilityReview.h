#pragma once

#include "Accessibility/AdaptiveDeadzoneAdvisor.h"
#include "Accessibility/ControlReadiness.h"
#include "Accessibility/Diagnostics.h"
#include "Accessibility/InputLatency.h"

#include <cstddef>

namespace latebrake::accessibility
{
struct AccessibilityReview final
{
    bool profileValid = false;
    bool readyForPortableUse = false;
    bool preferredDeviceConnected = false;
    std::size_t diagnosticErrors = 0;
    std::size_t diagnosticWarnings = 0;
    double inputP95Milliseconds = 0.0;
    bool latencyEvidenceAvailable = false;
    bool deadzoneReviewRecommended = false;
    double recommendedDeadzone = 0.0;
};

inline AccessibilityReview BuildAccessibilityReview(
    const ControlProfile& profile,
    const InputDeviceTracker& tracker,
    const DeviceCapabilityProfile& capabilities,
    const InputLatencyTracker& latency,
    const DeadzoneAdvisor& deadzone,
    const AxisCalibration& steeringCalibration) noexcept
{
    AccessibilityReview result;
    const auto diagnostics = DiagnoseProfile(profile, &tracker);
    const auto readiness =
        EvaluateControlReadiness(profile, tracker, capabilities);
    const auto latencySummary = latency.Summary();
    const auto deadzoneAdvice = deadzone.Advise(steeringCalibration);

    result.profileValid = ValidateControlProfile(profile).Ok();
    result.readyForPortableUse = readiness.Ready();
    result.diagnosticErrors =
        diagnostics.CountSeverity(DiagnosticSeverity::Error);
    result.diagnosticWarnings =
        diagnostics.CountSeverity(DiagnosticSeverity::Warning);
    result.inputP95Milliseconds = latencySummary.p95Milliseconds;
    result.latencyEvidenceAvailable = latencySummary.enoughEvidence;
    result.deadzoneReviewRecommended =
        deadzoneAdvice.increaseRecommended ||
        deadzoneAdvice.decreaseRecommended;
    result.recommendedDeadzone = deadzoneAdvice.recommendedDeadzone;

    for (std::size_t i = 0; i < MaximumDevices; ++i)
    {
        const auto* slot = tracker.Slot(i);
        if (slot &&
            slot->Active() &&
            slot->kind == profile.preferredDevice)
        {
            result.preferredDeviceConnected = true;
            break;
        }
    }
    return result;
}
} // namespace latebrake::accessibility
