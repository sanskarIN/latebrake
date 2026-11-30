#pragma once

#include "Racecraft/PhysicalRaceTelemetryHistory.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::racecraft::telemetry
{
struct PackSettings final
{
    double MaximumSamePackGapCm = 1800.0;
    double MaximumSamePackLateralCm = 650.0;
    double MaximumSplitMergeGapCm = 2600.0;
    double MinimumStableSeconds = 0.20;
    int MinimumPackCars = 2;
};

inline bool ValidPackSettings(const PackSettings& settings) noexcept
{
    return Finite(settings.MaximumSamePackGapCm) &&
        settings.MaximumSamePackGapCm > 0.0 &&
        Finite(settings.MaximumSamePackLateralCm) &&
        settings.MaximumSamePackLateralCm > 0.0 &&
        Finite(settings.MaximumSplitMergeGapCm) &&
        settings.MaximumSplitMergeGapCm >= settings.MaximumSamePackGapCm &&
        Finite(settings.MinimumStableSeconds) &&
        settings.MinimumStableSeconds >= 0.0 &&
        settings.MinimumPackCars >= 2 && settings.MinimumPackCars <= FleetSize;
}

struct PackGroup final
{
    std::array<int, FleetSize> Slots{};
    int Count = 0;
    int LeaderSlot = -1;
    int TailSlot = -1;
    double FrontTrackDistanceCm = 0.0;
    double RearTrackDistanceCm = 0.0;
    double SpanCm = 0.0;
    double MeanSpeedCmS = 0.0;
    double MinimumInternalGapCm = std::numeric_limits<double>::infinity();
    double MaximumInternalGapCm = 0.0;
    bool ContainsOverlap = false;
    bool ContainsNearMiss = false;
    bool Valid = false;
};

struct PackSnapshot final
{
    std::array<PackGroup, FleetSize> Groups{};
    std::array<int, FleetSize> GroupForSlot{};
    int GroupCount = 0;
    int LargestGroup = 0;
    int IsolatedCars = 0;
    double FleetSpanCm = 0.0;
    double ClosestInterPackGapCm = std::numeric_limits<double>::infinity();
    std::uint64_t Frame = 0;
    double ClockSeconds = 0.0;
    bool Valid = false;
};

inline std::array<int, FleetSize> SortSlotsByTrackDistance(const ReviewedFrame& frame) noexcept
{
    std::array<int, FleetSize> order{0, 1, 2, 3, 4, 5};
    std::stable_sort(order.begin(), order.end(), [&](int a, int b)
    {
        const auto& first = frame.Source.Cars[static_cast<std::size_t>(a)];
        const auto& second = frame.Source.Cars[static_cast<std::size_t>(b)];
        if (first.TrackDistanceCm == second.TrackDistanceCm)
        {
            return a < b;
        }
        return first.TrackDistanceCm > second.TrackDistanceCm;
    });
    return order;
}

inline bool PackAdjacent(const ReviewedFrame& frame,
                         int firstSlot,
                         int secondSlot,
                         const PackSettings& settings) noexcept
{
    if (!frame.Valid || !ValidPackSettings(settings))
    {
        return false;
    }
    const auto& first = frame.Source.Cars[static_cast<std::size_t>(firstSlot)];
    const auto& second = frame.Source.Cars[static_cast<std::size_t>(secondSlot)];
    const double forwardGap = std::abs(first.TrackDistanceCm - second.TrackDistanceCm);
    const double lateralGap = std::abs(first.TrackLateralOffsetCm - second.TrackLateralOffsetCm);
    return forwardGap <= settings.MaximumSamePackGapCm &&
        lateralGap <= settings.MaximumSamePackLateralCm;
}

inline PackGroup BuildPackGroup(const ReviewedFrame& frame,
                                const std::array<int, FleetSize>& ordered,
                                int begin,
                                int end) noexcept
{
    PackGroup group;
    if (!frame.Valid || begin < 0 || end < begin || end >= FleetSize)
    {
        return group;
    }
    group.Count = end - begin + 1;
    group.LeaderSlot = ordered[static_cast<std::size_t>(begin)];
    group.TailSlot = ordered[static_cast<std::size_t>(end)];
    group.FrontTrackDistanceCm =
        frame.Source.Cars[static_cast<std::size_t>(group.LeaderSlot)].TrackDistanceCm;
    group.RearTrackDistanceCm =
        frame.Source.Cars[static_cast<std::size_t>(group.TailSlot)].TrackDistanceCm;
    group.SpanCm = std::max(0.0, group.FrontTrackDistanceCm - group.RearTrackDistanceCm);
    double speedSum = 0.0;
    for (int index = begin; index <= end; ++index)
    {
        const int slot = ordered[static_cast<std::size_t>(index)];
        group.Slots[static_cast<std::size_t>(index - begin)] = slot;
        speedSum += frame.SpeedsCmS[static_cast<std::size_t>(slot)];
        if (index > begin)
        {
            const int priorSlot = ordered[static_cast<std::size_t>(index - 1)];
            const double gap = std::abs(
                frame.Source.Cars[static_cast<std::size_t>(priorSlot)].TrackDistanceCm -
                frame.Source.Cars[static_cast<std::size_t>(slot)].TrackDistanceCm);
            group.MinimumInternalGapCm = std::min(group.MinimumInternalGapCm, gap);
            group.MaximumInternalGapCm = std::max(group.MaximumInternalGapCm, gap);
        }
    }
    for (int first = 0; first < group.Count; ++first)
    {
        for (int second = first + 1; second < group.Count; ++second)
        {
            const int pairIndex = PairIndex(
                group.Slots[static_cast<std::size_t>(first)],
                group.Slots[static_cast<std::size_t>(second)]);
            if (pairIndex < 0)
            {
                continue;
            }
            const auto& pair = frame.Pairs[static_cast<std::size_t>(pairIndex)];
            group.ContainsOverlap = group.ContainsOverlap || pair.Overlapping;
            group.ContainsNearMiss = group.ContainsNearMiss || pair.NearMiss;
        }
    }
    group.MeanSpeedCmS = speedSum / static_cast<double>(group.Count);
    if (group.Count == 1)
    {
        group.MinimumInternalGapCm = 0.0;
    }
    group.Valid = group.Count > 0 && group.LeaderSlot >= 0 &&
        group.TailSlot >= 0 && Finite(group.FrontTrackDistanceCm) &&
        Finite(group.RearTrackDistanceCm) && Finite(group.SpanCm) &&
        Finite(group.MeanSpeedCmS) && Finite(group.MinimumInternalGapCm) &&
        Finite(group.MaximumInternalGapCm);
    return group;
}

inline PackSnapshot AnalyzePackSnapshot(const ReviewedFrame& frame,
                                        const PackSettings& settings = {}) noexcept
{
    PackSnapshot out;
    out.GroupForSlot.fill(-1);
    if (!frame.Valid || !ValidPackSettings(settings))
    {
        return out;
    }
    const auto ordered = SortSlotsByTrackDistance(frame);
    int groupBegin = 0;
    for (int index = 1; index <= FleetSize; ++index)
    {
        const bool boundary = index == FleetSize ||
            !PackAdjacent(frame,
                ordered[static_cast<std::size_t>(index - 1)],
                ordered[static_cast<std::size_t>(index)], settings);
        if (!boundary)
        {
            continue;
        }
        const int groupIndex = out.GroupCount;
        auto group = BuildPackGroup(frame, ordered, groupBegin, index - 1);
        if (!group.Valid)
        {
            return {};
        }
        out.Groups[static_cast<std::size_t>(groupIndex)] = group;
        for (int member = 0; member < group.Count; ++member)
        {
            const int slot = group.Slots[static_cast<std::size_t>(member)];
            out.GroupForSlot[static_cast<std::size_t>(slot)] = groupIndex;
        }
        out.LargestGroup = std::max(out.LargestGroup, group.Count);
        out.IsolatedCars += group.Count == 1 ? 1 : 0;
        ++out.GroupCount;
        groupBegin = index;
    }
    if (out.GroupCount > 1)
    {
        for (int index = 1; index < out.GroupCount; ++index)
        {
            const auto& front = out.Groups[static_cast<std::size_t>(index - 1)];
            const auto& rear = out.Groups[static_cast<std::size_t>(index)];
            const double gap = std::max(0.0,
                front.RearTrackDistanceCm - rear.FrontTrackDistanceCm);
            out.ClosestInterPackGapCm = std::min(out.ClosestInterPackGapCm, gap);
        }
    }
    else
    {
        out.ClosestInterPackGapCm = 0.0;
    }
    const auto& leader = frame.Source.Cars[static_cast<std::size_t>(ordered.front())];
    const auto& tail = frame.Source.Cars[static_cast<std::size_t>(ordered.back())];
    out.FleetSpanCm = std::max(0.0, leader.TrackDistanceCm - tail.TrackDistanceCm);
    out.Frame = frame.Source.Cars.front().Identity.Frame;
    out.ClockSeconds = frame.Source.PhysicsClockSeconds;
    out.Valid = out.GroupCount > 0 && out.GroupCount <= FleetSize &&
        out.LargestGroup > 0 && out.Frame != 0 &&
        Finite(out.ClockSeconds) && Finite(out.FleetSpanCm) &&
        Finite(out.ClosestInterPackGapCm);
    return out;
}

enum class PackTransitionKind : std::uint8_t
{
    Stable,
    Merged,
    Split,
    Reconfigured
};

struct PackTransition final
{
    PackTransitionKind Kind = PackTransitionKind::Stable;
    int PreviousGroups = 0;
    int CurrentGroups = 0;
    int PreviousLargestGroup = 0;
    int CurrentLargestGroup = 0;
    int ChangedMembershipCars = 0;
    double FleetSpanDeltaCm = 0.0;
    double DurationSincePreviousSeconds = 0.0;
    bool Valid = false;
};

inline PackTransition ComparePackSnapshots(const PackSnapshot& previous,
                                           const PackSnapshot& current) noexcept
{
    PackTransition out;
    if (!previous.Valid || !current.Valid || current.Frame <= previous.Frame ||
        current.ClockSeconds <= previous.ClockSeconds)
    {
        return out;
    }
    out.PreviousGroups = previous.GroupCount;
    out.CurrentGroups = current.GroupCount;
    out.PreviousLargestGroup = previous.LargestGroup;
    out.CurrentLargestGroup = current.LargestGroup;
    out.FleetSpanDeltaCm = current.FleetSpanCm - previous.FleetSpanCm;
    out.DurationSincePreviousSeconds = current.ClockSeconds - previous.ClockSeconds;
    for (int slot = 0; slot < FleetSize; ++slot)
    {
        if (previous.GroupForSlot[static_cast<std::size_t>(slot)] !=
            current.GroupForSlot[static_cast<std::size_t>(slot)])
        {
            ++out.ChangedMembershipCars;
        }
    }
    if (current.GroupCount < previous.GroupCount)
    {
        out.Kind = PackTransitionKind::Merged;
    }
    else if (current.GroupCount > previous.GroupCount)
    {
        out.Kind = PackTransitionKind::Split;
    }
    else if (out.ChangedMembershipCars > 0)
    {
        out.Kind = PackTransitionKind::Reconfigured;
    }
    out.Valid = Finite(out.FleetSpanDeltaCm) &&
        Finite(out.DurationSincePreviousSeconds) &&
        out.DurationSincePreviousSeconds > 0.0;
    return out;
}

struct PackWindowStats final
{
    std::size_t Frames = 0;
    double DurationSeconds = 0.0;
    double MeanGroups = 0.0;
    double MeanLargestGroup = 0.0;
    double MeanFleetSpanCm = 0.0;
    double MaximumFleetSpanCm = 0.0;
    double MeanClosestInterPackGapCm = 0.0;
    std::uint64_t MergeTransitions = 0;
    std::uint64_t SplitTransitions = 0;
    std::uint64_t ReconfiguredTransitions = 0;
    std::array<double, FleetSize> TimeInMultiCarPackSeconds{};
    std::array<double, FleetSize> TimeIsolatedSeconds{};
    bool Valid = false;
};

inline PackWindowStats AnalyzePackWindow(const PhysicalRaceTelemetryHistory& history,
                                         HistoryWindow window,
                                         const PackSettings& settings = {}) noexcept
{
    PackWindowStats out;
    if (!window.Valid || !ValidPackSettings(settings) ||
        window.EndOldestIndex >= history.Size())
    {
        return out;
    }
    WeightedStats groups;
    WeightedStats largest;
    WeightedStats span;
    WeightedStats interPack;
    PackSnapshot previous{};
    bool hasPrevious = false;
    for (std::size_t index = window.BeginOldestIndex;
         index <= window.EndOldestIndex; ++index)
    {
        const auto* frame = history.OldestFirst(index);
        if (!frame)
        {
            return {};
        }
        const auto snapshot = AnalyzePackSnapshot(*frame, settings);
        if (!snapshot.Valid)
        {
            return {};
        }
        const double weight = frame->Source.DeltaSeconds;
        if (!groups.Observe(static_cast<double>(snapshot.GroupCount), weight) ||
            !largest.Observe(static_cast<double>(snapshot.LargestGroup), weight) ||
            !span.Observe(snapshot.FleetSpanCm, weight) ||
            !interPack.Observe(snapshot.ClosestInterPackGapCm, weight))
        {
            return {};
        }
        for (int slot = 0; slot < FleetSize; ++slot)
        {
            const int groupIndex = snapshot.GroupForSlot[static_cast<std::size_t>(slot)];
            if (groupIndex < 0)
            {
                return {};
            }
            const int members = snapshot.Groups[static_cast<std::size_t>(groupIndex)].Count;
            if (members >= settings.MinimumPackCars)
            {
                out.TimeInMultiCarPackSeconds[static_cast<std::size_t>(slot)] += weight;
            }
            else
            {
                out.TimeIsolatedSeconds[static_cast<std::size_t>(slot)] += weight;
            }
        }
        if (hasPrevious)
        {
            const auto transition = ComparePackSnapshots(previous, snapshot);
            if (!transition.Valid)
            {
                return {};
            }
            out.MergeTransitions += transition.Kind == PackTransitionKind::Merged ? 1U : 0U;
            out.SplitTransitions += transition.Kind == PackTransitionKind::Split ? 1U : 0U;
            out.ReconfiguredTransitions +=
                transition.Kind == PackTransitionKind::Reconfigured ? 1U : 0U;
        }
        previous = snapshot;
        hasPrevious = true;
        ++out.Frames;
        out.DurationSeconds += weight;
    }
    out.MeanGroups = groups.Valid() ? groups.Mean() : 0.0;
    out.MeanLargestGroup = largest.Valid() ? largest.Mean() : 0.0;
    out.MeanFleetSpanCm = span.Valid() ? span.Mean() : 0.0;
    out.MaximumFleetSpanCm = span.Valid() ? span.Maximum : 0.0;
    out.MeanClosestInterPackGapCm = interPack.Valid() ? interPack.Mean() : 0.0;
    out.Valid = out.Frames == window.FrameCount && out.Frames > 0 &&
        Finite(out.DurationSeconds) && Finite(out.MeanGroups) &&
        Finite(out.MeanLargestGroup) && Finite(out.MeanFleetSpanCm) &&
        Finite(out.MaximumFleetSpanCm) && Finite(out.MeanClosestInterPackGapCm);
    return out;
}

} // namespace latebrake::racecraft::telemetry
