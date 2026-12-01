#pragma once

#include "Controls/ControlSessionTrace.h"
#include "Controls/ControlAxisCalibration.h"
#include <algorithm>
#include <cmath>

namespace latebrake::controls
{
struct SensitivityTuningPolicy final
{
    double MinimumEvidenceSeconds = 60.0;
    double HighSteeringActivity = 0.65;
    double LowSteeringActivity = 0.22;
    double MaximumSuggestedExpoChange = 0.20;
    double MaximumSuggestedGainChange = 0.10;
    bool NeverApplyAutomatically = true;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Finite(MinimumEvidenceSeconds) && MinimumEvidenceSeconds >= 10.0 &&
               MinimumEvidenceSeconds <= 3600.0 && Finite(HighSteeringActivity) &&
               Finite(LowSteeringActivity) && HighSteeringActivity > LowSteeringActivity &&
               HighSteeringActivity <= 1.0 && LowSteeringActivity >= 0.0 &&
               Finite(MaximumSuggestedExpoChange) && MaximumSuggestedExpoChange > 0.0 &&
               MaximumSuggestedExpoChange <= 1.0 && Finite(MaximumSuggestedGainChange) &&
               MaximumSuggestedGainChange > 0.0 && MaximumSuggestedGainChange <= 0.5;
    }
};

struct SensitivitySuggestion final
{
    CurveParameters Current{};
    CurveParameters Suggested{};
    double Confidence = 0.0;
    double EvidenceSeconds = 0.0;
    double MeanSteeringActivity = 0.0;
    double PeakSteeringActivity = 0.0;
    bool SuggestIncreaseExpo = false;
    bool SuggestDecreaseExpo = false;
    bool SuggestReduceGain = false;
    bool AppliesAutomatically = false;
    bool Valid = false;
};

inline SensitivitySuggestion SuggestSteeringCurve(const ControlTraceReview& trace,
                                                  CurveParameters current,
                                                  SensitivityTuningPolicy policy = {}) noexcept
{
    SensitivitySuggestion suggestion;
    suggestion.Current = current;
    suggestion.Suggested = current;
    if (!trace.Valid || !current.Valid() || !policy.Valid()) return suggestion;
    suggestion.EvidenceSeconds = trace.DurationSeconds;
    suggestion.MeanSteeringActivity = trace.SteeringMeanAbs;
    suggestion.PeakSteeringActivity = trace.SteeringPeakAbs;
    if (trace.DurationSeconds < policy.MinimumEvidenceSeconds)
    {
        suggestion.Valid = true;
        return suggestion;
    }
    const double evidence = Clamp01(trace.DurationSeconds / (policy.MinimumEvidenceSeconds * 5.0));
    suggestion.Confidence = evidence;
    if (trace.SteeringMeanAbs > policy.HighSteeringActivity)
    {
        suggestion.SuggestIncreaseExpo = true;
        suggestion.SuggestReduceGain = trace.SteeringPeakAbs > 0.95;
        suggestion.Suggested.Expo = std::min(4.0,
            current.Expo + policy.MaximumSuggestedExpoChange * evidence);
        if (suggestion.SuggestReduceGain)
            suggestion.Suggested.Gain = std::max(0.25,
                current.Gain - policy.MaximumSuggestedGainChange * evidence);
    }
    else if (trace.SteeringMeanAbs < policy.LowSteeringActivity && trace.SteeringPeakAbs < 0.75)
    {
        suggestion.SuggestDecreaseExpo = true;
        suggestion.Suggested.Expo = std::max(-0.8,
            current.Expo - policy.MaximumSuggestedExpoChange * evidence);
    }
    const auto audit = AuditCurve(suggestion.Suggested);
    if (!audit.Valid || !audit.Monotonic || !audit.Bounded)
    {
        suggestion.Suggested = current;
        suggestion.SuggestIncreaseExpo = false;
        suggestion.SuggestDecreaseExpo = false;
        suggestion.SuggestReduceGain = false;
    }
    suggestion.AppliesAutomatically = !policy.NeverApplyAutomatically;
    suggestion.Valid = true;
    return suggestion;
}

} // namespace latebrake::controls
