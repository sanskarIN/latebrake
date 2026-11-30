#pragma once

#include "Controls/ControlDeviceHealth.h"
#include "Controls/ControlInputJournal.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
enum class ReliabilityGrade : std::uint8_t
{
    Unknown,
    Excellent,
    Good,
    Marginal,
    Poor,
    Unsafe
};

struct ReliabilityThresholds final
{
    double ExcellentAcceptance = 0.995;
    double GoodAcceptance = 0.98;
    double MarginalAcceptance = 0.93;
    double MaximumGoodP95LatencyMs = 45.0;
    double MaximumMarginalP95LatencyMs = 80.0;
    double MaximumUnsafeP95LatencyMs = 180.0;
    std::uint64_t MinimumSamples = 20;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Finite(ExcellentAcceptance) && Finite(GoodAcceptance) &&
               Finite(MarginalAcceptance) && ExcellentAcceptance <= 1.0 &&
               ExcellentAcceptance > GoodAcceptance && GoodAcceptance > MarginalAcceptance &&
               MarginalAcceptance > 0.5 && Finite(MaximumGoodP95LatencyMs) &&
               Finite(MaximumMarginalP95LatencyMs) && Finite(MaximumUnsafeP95LatencyMs) &&
               MaximumGoodP95LatencyMs > 0.0 &&
               MaximumMarginalP95LatencyMs > MaximumGoodP95LatencyMs &&
               MaximumUnsafeP95LatencyMs > MaximumMarginalP95LatencyMs &&
               MinimumSamples > 0;
    }
};

struct ReliabilityReport final
{
    ReliabilityGrade Grade = ReliabilityGrade::Unknown;
    double AcceptanceRatio = 0.0;
    double RejectionRatio = 0.0;
    double P95LatencyMs = 0.0;
    double DeviceSwitchesPerMinute = 0.0;
    std::uint64_t Samples = 0;
    std::uint64_t Rejected = 0;
    bool EnoughEvidence = false;
    bool InputClockStable = false;
    bool SafeForDriving = false;
    bool Valid = false;
};

inline ReliabilityReport ReviewReliability(const JournalSummary& journal,
                                           const LatencyReport& latency,
                                           ReliabilityThresholds thresholds = {}) noexcept
{
    ReliabilityReport report;
    if (!journal.Valid || !latency.Valid || !thresholds.Valid()) return report;
    if (journal.TotalObserved == 0 || latency.Samples == 0) return report;
    report.Samples = journal.TotalObserved;
    report.Rejected = journal.Rejected;
    report.AcceptanceRatio = static_cast<double>(journal.Accepted) /
                             static_cast<double>(journal.TotalObserved);
    report.RejectionRatio = static_cast<double>(journal.Rejected) /
                            static_cast<double>(journal.TotalObserved);
    report.P95LatencyMs = latency.P95DispatchMs;
    if (journal.DurationSeconds > ControlEpsilon)
        report.DeviceSwitchesPerMinute = static_cast<double>(journal.DeviceSwitches) *
                                          60.0 / journal.DurationSeconds;
    report.EnoughEvidence = report.Samples >= thresholds.MinimumSamples &&
                            latency.Samples >= thresholds.MinimumSamples;
    report.InputClockStable = latency.SourceClockMonotonic;

    if (!report.EnoughEvidence)
        report.Grade = ReliabilityGrade::Unknown;
    else if (!report.InputClockStable || report.P95LatencyMs >= thresholds.MaximumUnsafeP95LatencyMs ||
             report.AcceptanceRatio < 0.75)
        report.Grade = ReliabilityGrade::Unsafe;
    else if (report.AcceptanceRatio >= thresholds.ExcellentAcceptance &&
             report.P95LatencyMs <= thresholds.MaximumGoodP95LatencyMs * 0.75)
        report.Grade = ReliabilityGrade::Excellent;
    else if (report.AcceptanceRatio >= thresholds.GoodAcceptance &&
             report.P95LatencyMs <= thresholds.MaximumGoodP95LatencyMs)
        report.Grade = ReliabilityGrade::Good;
    else if (report.AcceptanceRatio >= thresholds.MarginalAcceptance &&
             report.P95LatencyMs <= thresholds.MaximumMarginalP95LatencyMs)
        report.Grade = ReliabilityGrade::Marginal;
    else
        report.Grade = ReliabilityGrade::Poor;

    report.SafeForDriving = report.Grade == ReliabilityGrade::Excellent ||
                            report.Grade == ReliabilityGrade::Good ||
                            report.Grade == ReliabilityGrade::Marginal;
    report.Valid = Finite(report.AcceptanceRatio) && Finite(report.RejectionRatio) &&
                   Finite(report.P95LatencyMs) && Finite(report.DeviceSwitchesPerMinute);
    return report;
}

inline double ReliabilityScore(const ReliabilityReport& report) noexcept
{
    if (!report.Valid || !report.EnoughEvidence) return 0.0;
    const double acceptance = Clamp01((report.AcceptanceRatio - 0.70) / 0.30);
    const double latency = Clamp01(1.0 - report.P95LatencyMs / 200.0);
    const double stability = report.InputClockStable ? 1.0 : 0.0;
    const double switchingPenalty = Clamp01(report.DeviceSwitchesPerMinute / 30.0);
    return Clamp01(0.55 * acceptance + 0.30 * latency + 0.15 * stability -
                   0.10 * switchingPenalty);
}

} // namespace latebrake::controls
