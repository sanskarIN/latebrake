#pragma once

#include "Controls/ControlLatencyAnalysis.h"
#include "Controls/ControlReliabilityReview.h"
#include <algorithm>
#include <cmath>

namespace latebrake::controls
{
struct InputQualityWeights final
{
    double Acceptance = 0.35;
    double Latency = 0.30;
    double ClockStability = 0.15;
    double DeviceStability = 0.10;
    double Calibration = 0.10;

    [[nodiscard]] bool Valid() const noexcept
    {
        if (!Finite(Acceptance) || !Finite(Latency) || !Finite(ClockStability) ||
            !Finite(DeviceStability) || !Finite(Calibration)) return false;
        if (Acceptance < 0.0 || Latency < 0.0 || ClockStability < 0.0 ||
            DeviceStability < 0.0 || Calibration < 0.0) return false;
        return Approx(Acceptance + Latency + ClockStability + DeviceStability + Calibration,
                      1.0, 1.0e-6);
    }
};

struct InputQualityReport final
{
    double AcceptanceScore = 0.0;
    double LatencyScore = 0.0;
    double ClockScore = 0.0;
    double DeviceStabilityScore = 0.0;
    double CalibrationScore = 0.0;
    double Overall = 0.0;
    bool EnoughEvidence = false;
    bool Safe = false;
    bool Valid = false;
};

inline InputQualityReport BuildInputQuality(const ReliabilityReport& reliability,
                                            const CalibrationQuality* calibration,
                                            InputQualityWeights weights = {}) noexcept
{
    InputQualityReport report;
    if (!reliability.Valid || !weights.Valid()) return report;
    report.AcceptanceScore = Clamp01((reliability.AcceptanceRatio - 0.70) / 0.30);
    report.LatencyScore = Clamp01(1.0 - reliability.P95LatencyMs / 180.0);
    report.ClockScore = reliability.InputClockStable ? 1.0 : 0.0;
    report.DeviceStabilityScore = Clamp01(1.0 - reliability.DeviceSwitchesPerMinute / 40.0);
    report.CalibrationScore = 0.5;
    if (calibration && calibration->Valid)
    {
        const double travel = Clamp01(calibration->Coverage);
        const double rest = Clamp01(1.0 - calibration->RestNoise / 0.10);
        const double bias = Clamp01(1.0 - calibration->CenterBias / 0.20);
        report.CalibrationScore = (travel + rest + bias) / 3.0;
    }
    report.Overall = Clamp01(weights.Acceptance * report.AcceptanceScore +
                             weights.Latency * report.LatencyScore +
                             weights.ClockStability * report.ClockScore +
                             weights.DeviceStability * report.DeviceStabilityScore +
                             weights.Calibration * report.CalibrationScore);
    report.EnoughEvidence = reliability.EnoughEvidence;
    report.Safe = report.EnoughEvidence && reliability.SafeForDriving && report.Overall >= 0.55;
    report.Valid = true;
    return report;
}

} // namespace latebrake::controls
