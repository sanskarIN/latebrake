#pragma once

#include "Controls/ControlSessionTrace.h"
#include "Controls/ControlReliabilityReview.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
struct ActionUsage final
{
    ControlAction Action = ControlAction::None;
    std::uint64_t AcceptedSamples = 0;
    std::uint64_t RejectedSamples = 0;
    double MeanAbsValue = 0.0;
    double MaximumAbsValue = 0.0;
    DeviceKind MostRecentDevice = DeviceKind::Unknown;
    bool Valid = false;
};

struct ControlTelemetrySummary final
{
    std::array<ActionUsage, static_cast<std::size_t>(ControlAction::Count)> Actions{};
    JournalSummary Journal{};
    ControlTraceReview Trace{};
    LatencyReport Latency{};
    ReliabilityReport Reliability{};
    std::uint64_t ProfileRevision = 0;
    double SessionSeconds = 0.0;
    bool ContainsRawPersonalText = false;
    bool ContainsNetworkIdentity = false;
    bool AltersRaceState = false;
    bool Valid = false;
};

inline ControlTelemetrySummary BuildTelemetrySummary(const InputJournal& journal,
                                                      const ControlSessionTrace& trace,
                                                      const LatencyReport& latency,
                                                      std::uint64_t profileRevision) noexcept
{
    ControlTelemetrySummary summary;
    summary.Journal = journal.Summary();
    summary.Trace = trace.Review();
    summary.Latency = latency;
    summary.ProfileRevision = profileRevision;
    if (!summary.Journal.Valid || !summary.Trace.Valid || !summary.Latency.Valid || profileRevision == 0)
        return summary;
    std::array<double, static_cast<std::size_t>(ControlAction::Count)> sums{};
    for (std::size_t i = 0; i < journal.Size(); ++i)
    {
        const auto* entry = journal.OldestFirst(i);
        if (!entry || !entry->Valid || entry->Action <= ControlAction::None ||
            entry->Action >= ControlAction::Count) continue;
        const auto index = static_cast<std::size_t>(entry->Action);
        auto& usage = summary.Actions[index];
        usage.Action = entry->Action;
        if (entry->Accepted) ++usage.AcceptedSamples;
        else ++usage.RejectedSamples;
        const double magnitude = std::abs(entry->OutputValue);
        sums[index] += magnitude;
        usage.MaximumAbsValue = std::max(usage.MaximumAbsValue, magnitude);
        usage.MostRecentDevice = entry->Sample.Device.Kind;
        usage.Valid = true;
    }
    for (std::size_t i = 1; i < summary.Actions.size(); ++i)
    {
        auto& usage = summary.Actions[i];
        const auto count = usage.AcceptedSamples + usage.RejectedSamples;
        if (count > 0) usage.MeanAbsValue = sums[i] / static_cast<double>(count);
    }
    summary.Reliability = ReviewReliability(summary.Journal, summary.Latency);
    summary.SessionSeconds = summary.Trace.DurationSeconds;
    summary.Valid = summary.Reliability.Valid;
    return summary;
}

inline bool TelemetrySafeToPersist(const ControlTelemetrySummary& summary) noexcept
{
    return summary.Valid && !summary.ContainsRawPersonalText && !summary.ContainsNetworkIdentity &&
           !summary.AltersRaceState;
}

} // namespace latebrake::controls
