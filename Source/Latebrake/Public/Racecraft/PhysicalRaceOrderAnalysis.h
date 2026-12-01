#pragma once

#include "Racecraft/PhysicalRaceTelemetryHistory.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::racecraft::telemetry
{
// Observed physical order is deliberately not an official classification.
// It is derived only from the monotonic track-distance evidence already
// qualified by PhysicalRaceTelemetryHistory and is intended for replay,
// diagnostics and coaching.
struct OrderSettings final
{
    double MinimumMeaningfulGapCm = 25.0;
    double BattleGapCm = 1200.0;
    double CloseBattleGapCm = 500.0;
    double TieToleranceCm = 1.0;
    std::size_t MinimumWindowFrames = 2;
};

inline bool ValidOrderSettings(const OrderSettings& settings) noexcept
{
    return Finite(settings.MinimumMeaningfulGapCm) &&
        settings.MinimumMeaningfulGapCm >= 0.0 &&
        Finite(settings.BattleGapCm) && settings.BattleGapCm > 0.0 &&
        Finite(settings.CloseBattleGapCm) && settings.CloseBattleGapCm > 0.0 &&
        settings.CloseBattleGapCm <= settings.BattleGapCm &&
        Finite(settings.TieToleranceCm) && settings.TieToleranceCm >= 0.0 &&
        settings.MinimumWindowFrames >= 2;
}

struct ObservedOrderEntry final
{
    int Slot = -1;
    int ObservedPosition = -1;
    std::uint64_t Actor = 0;
    double TrackDistanceCm = 0.0;
    double SpeedCmS = 0.0;
    double GapToAheadCm = std::numeric_limits<double>::infinity();
    double GapToBehindCm = std::numeric_limits<double>::infinity();
    bool InBattleWithAhead = false;
    bool InCloseBattleWithAhead = false;
    bool InBattleWithBehind = false;
    bool InCloseBattleWithBehind = false;
    bool OriginalPhysicsVerified = false;
    bool Valid = false;
};

struct ObservedOrderSnapshot final
{
    std::array<ObservedOrderEntry, FleetSize> ByPosition{};
    std::array<int, FleetSize> PositionForSlot{};
    std::array<int, FleetSize> SlotForPosition{};
    std::uint64_t Frame = 0;
    double ClockSeconds = 0.0;
    double LeaderToTailSpanCm = 0.0;
    double SmallestAdjacentGapCm = std::numeric_limits<double>::infinity();
    int BattleAdjacentPairs = 0;
    int CloseBattleAdjacentPairs = 0;
    bool OfficialClassificationIssued = false;
    bool VehicleControlModified = false;
    bool Valid = false;
};

inline std::array<int, FleetSize> SortObservedOrder(const ReviewedFrame& frame,
                                                    OrderSettings settings) noexcept
{
    std::array<int, FleetSize> order{0, 1, 2, 3, 4, 5};
    if (!frame.Valid || !ValidOrderSettings(settings))
    {
        return order;
    }
    std::stable_sort(order.begin(), order.end(), [&](int lhs, int rhs)
    {
        const auto& a = frame.Source.Cars[static_cast<std::size_t>(lhs)];
        const auto& b = frame.Source.Cars[static_cast<std::size_t>(rhs)];
        const double delta = a.TrackDistanceCm - b.TrackDistanceCm;
        if (std::abs(delta) > settings.TieToleranceCm)
        {
            return delta > 0.0;
        }
        if (a.Identity.Actor != b.Identity.Actor)
        {
            return a.Identity.Actor < b.Identity.Actor;
        }
        return lhs < rhs;
    });
    return order;
}

inline ObservedOrderSnapshot AnalyzeObservedOrder(const ReviewedFrame& frame,
                                                   OrderSettings settings = {}) noexcept
{
    ObservedOrderSnapshot out;
    out.PositionForSlot.fill(-1);
    out.SlotForPosition.fill(-1);
    if (!frame.Valid || !ValidOrderSettings(settings))
    {
        return out;
    }
    const auto order = SortObservedOrder(frame, settings);
    for (int position = 0; position < FleetSize; ++position)
    {
        const int slot = order[static_cast<std::size_t>(position)];
        const auto& car = frame.Source.Cars[static_cast<std::size_t>(slot)];
        auto& entry = out.ByPosition[static_cast<std::size_t>(position)];
        entry.Slot = slot;
        entry.ObservedPosition = position + 1;
        entry.Actor = car.Identity.Actor;
        entry.TrackDistanceCm = car.TrackDistanceCm;
        entry.SpeedCmS = frame.SpeedsCmS[static_cast<std::size_t>(slot)];
        entry.OriginalPhysicsVerified = car.OriginalCollisionBody &&
            car.OriginalPavement && car.LiveVelocityQualified;
        out.PositionForSlot[static_cast<std::size_t>(slot)] = position + 1;
        out.SlotForPosition[static_cast<std::size_t>(position)] = slot;
        entry.Valid = entry.Actor != 0 && entry.OriginalPhysicsVerified &&
            Finite(entry.TrackDistanceCm) && Finite(entry.SpeedCmS);
        if (!entry.Valid)
        {
            return {};
        }
    }
    for (int position = 0; position < FleetSize; ++position)
    {
        auto& entry = out.ByPosition[static_cast<std::size_t>(position)];
        if (position > 0)
        {
            const auto& ahead = out.ByPosition[static_cast<std::size_t>(position - 1)];
            entry.GapToAheadCm = std::max(0.0,
                ahead.TrackDistanceCm - entry.TrackDistanceCm);
            entry.InBattleWithAhead = entry.GapToAheadCm <= settings.BattleGapCm;
            entry.InCloseBattleWithAhead =
                entry.GapToAheadCm <= settings.CloseBattleGapCm;
            out.SmallestAdjacentGapCm = std::min(out.SmallestAdjacentGapCm,
                                                  entry.GapToAheadCm);
            out.BattleAdjacentPairs += entry.InBattleWithAhead ? 1 : 0;
            out.CloseBattleAdjacentPairs += entry.InCloseBattleWithAhead ? 1 : 0;
        }
        if (position + 1 < FleetSize)
        {
            const auto& behind = out.ByPosition[static_cast<std::size_t>(position + 1)];
            entry.GapToBehindCm = std::max(0.0,
                entry.TrackDistanceCm - behind.TrackDistanceCm);
            entry.InBattleWithBehind = entry.GapToBehindCm <= settings.BattleGapCm;
            entry.InCloseBattleWithBehind =
                entry.GapToBehindCm <= settings.CloseBattleGapCm;
        }
    }
    out.Frame = frame.Source.Cars.front().Identity.Frame;
    out.ClockSeconds = frame.Source.PhysicsClockSeconds;
    out.LeaderToTailSpanCm = std::max(0.0,
        out.ByPosition.front().TrackDistanceCm -
        out.ByPosition.back().TrackDistanceCm);
    out.Valid = out.Frame != 0 && Finite(out.ClockSeconds) &&
        Finite(out.LeaderToTailSpanCm) &&
        Finite(out.SmallestAdjacentGapCm) &&
        !out.OfficialClassificationIssued && !out.VehicleControlModified;
    return out;
}

enum class ObservedOrderChangeKind : std::uint8_t
{
    None,
    AdjacentSwap,
    MultiCarReorder
};

struct ObservedOrderChange final
{
    ObservedOrderChangeKind Kind = ObservedOrderChangeKind::None;
    std::uint64_t EarlierFrame = 0;
    std::uint64_t LaterFrame = 0;
    int ChangedSlots = 0;
    int LargestPositionGain = 0;
    int LargestPositionLoss = 0;
    int GainerSlot = -1;
    int LoserSlot = -1;
    bool SameRoster = false;
    bool OfficialClassificationUntouched = true;
    bool Valid = false;
};

inline ObservedOrderChange CompareObservedOrder(const ObservedOrderSnapshot& earlier,
                                                const ObservedOrderSnapshot& later) noexcept
{
    ObservedOrderChange out;
    if (!earlier.Valid || !later.Valid || later.Frame <= earlier.Frame)
    {
        return out;
    }
    std::array<std::uint64_t, FleetSize> earlierActor{};
    std::array<std::uint64_t, FleetSize> laterActor{};
    for (int slot = 0; slot < FleetSize; ++slot)
    {
        const int ep = earlier.PositionForSlot[static_cast<std::size_t>(slot)];
        const int lp = later.PositionForSlot[static_cast<std::size_t>(slot)];
        if (ep <= 0 || lp <= 0)
        {
            return {};
        }
        earlierActor[static_cast<std::size_t>(slot)] =
            earlier.ByPosition[static_cast<std::size_t>(ep - 1)].Actor;
        laterActor[static_cast<std::size_t>(slot)] =
            later.ByPosition[static_cast<std::size_t>(lp - 1)].Actor;
    }
    if (earlierActor != laterActor)
    {
        return out;
    }
    out.SameRoster = true;
    for (int slot = 0; slot < FleetSize; ++slot)
    {
        const int before = earlier.PositionForSlot[static_cast<std::size_t>(slot)];
        const int after = later.PositionForSlot[static_cast<std::size_t>(slot)];
        const int gain = before - after;
        if (gain != 0)
        {
            ++out.ChangedSlots;
        }
        if (gain > out.LargestPositionGain)
        {
            out.LargestPositionGain = gain;
            out.GainerSlot = slot;
        }
        if (-gain > out.LargestPositionLoss)
        {
            out.LargestPositionLoss = -gain;
            out.LoserSlot = slot;
        }
    }
    if (out.ChangedSlots == 2 && out.LargestPositionGain == 1 &&
        out.LargestPositionLoss == 1)
    {
        out.Kind = ObservedOrderChangeKind::AdjacentSwap;
    }
    else if (out.ChangedSlots > 0)
    {
        out.Kind = ObservedOrderChangeKind::MultiCarReorder;
    }
    out.EarlierFrame = earlier.Frame;
    out.LaterFrame = later.Frame;
    out.Valid = out.SameRoster && out.OfficialClassificationUntouched;
    return out;
}

struct ObservedOrderWindowStats final
{
    std::size_t Frames = 0;
    std::size_t Transitions = 0;
    std::size_t AdjacentSwaps = 0;
    std::size_t MultiCarReorders = 0;
    std::array<int, FleetSize> NetPositionChange{};
    std::array<int, FleetSize> MaximumObservedPosition{};
    std::array<int, FleetSize> MinimumObservedPosition{};
    std::array<std::size_t, FleetSize> FramesInLead{};
    std::array<std::size_t, FleetSize> FramesInTopThree{};
    double MeanLeaderToTailSpanCm = 0.0;
    double MaximumLeaderToTailSpanCm = 0.0;
    double MeanSmallestAdjacentGapCm = 0.0;
    double MeanBattleAdjacentPairs = 0.0;
    double MeanCloseBattleAdjacentPairs = 0.0;
    bool OfficialClassificationUntouched = true;
    bool VehicleControlsUntouched = true;
    bool Valid = false;
};

inline ObservedOrderWindowStats AnalyzeObservedOrderWindow(
    const PhysicalRaceTelemetryHistory& history,
    HistoryWindow window,
    OrderSettings settings = {}) noexcept
{
    ObservedOrderWindowStats out;
    if (!window.Valid || !ValidOrderSettings(settings) ||
        window.FrameCount < settings.MinimumWindowFrames ||
        window.EndOldestIndex >= history.Size())
    {
        return out;
    }
    out.MinimumObservedPosition.fill(FleetSize + 1);
    WeightedStats span;
    WeightedStats minimumGap;
    WeightedStats battles;
    WeightedStats closeBattles;
    ObservedOrderSnapshot first{};
    ObservedOrderSnapshot previous{};
    bool hasPrevious = false;
    for (std::size_t index = window.BeginOldestIndex;
         index <= window.EndOldestIndex; ++index)
    {
        const auto* frame = history.OldestFirst(index);
        if (!frame)
        {
            return {};
        }
        const auto snapshot = AnalyzeObservedOrder(*frame, settings);
        if (!snapshot.Valid)
        {
            return {};
        }
        if (!hasPrevious)
        {
            first = snapshot;
        }
        else
        {
            const auto change = CompareObservedOrder(previous, snapshot);
            if (!change.Valid)
            {
                return {};
            }
            if (change.Kind != ObservedOrderChangeKind::None)
            {
                ++out.Transitions;
                out.AdjacentSwaps +=
                    change.Kind == ObservedOrderChangeKind::AdjacentSwap ? 1u : 0u;
                out.MultiCarReorders +=
                    change.Kind == ObservedOrderChangeKind::MultiCarReorder ? 1u : 0u;
            }
        }
        for (int slot = 0; slot < FleetSize; ++slot)
        {
            const int position = snapshot.PositionForSlot[static_cast<std::size_t>(slot)];
            out.MaximumObservedPosition[static_cast<std::size_t>(slot)] = std::max(
                out.MaximumObservedPosition[static_cast<std::size_t>(slot)], position);
            out.MinimumObservedPosition[static_cast<std::size_t>(slot)] = std::min(
                out.MinimumObservedPosition[static_cast<std::size_t>(slot)], position);
            out.FramesInLead[static_cast<std::size_t>(slot)] += position == 1 ? 1u : 0u;
            out.FramesInTopThree[static_cast<std::size_t>(slot)] += position <= 3 ? 1u : 0u;
        }
        const double weight = hasPrevious ? std::max(Epsilon,
            snapshot.ClockSeconds - previous.ClockSeconds) : 1.0;
        span.Observe(snapshot.LeaderToTailSpanCm, weight);
        minimumGap.Observe(snapshot.SmallestAdjacentGapCm, weight);
        battles.Observe(static_cast<double>(snapshot.BattleAdjacentPairs), weight);
        closeBattles.Observe(static_cast<double>(snapshot.CloseBattleAdjacentPairs), weight);
        previous = snapshot;
        hasPrevious = true;
        ++out.Frames;
    }
    for (int slot = 0; slot < FleetSize; ++slot)
    {
        out.NetPositionChange[static_cast<std::size_t>(slot)] =
            first.PositionForSlot[static_cast<std::size_t>(slot)] -
            previous.PositionForSlot[static_cast<std::size_t>(slot)];
    }
    out.MeanLeaderToTailSpanCm = span.Valid() ? span.Mean() : 0.0;
    out.MaximumLeaderToTailSpanCm = span.Valid() ? span.Maximum : 0.0;
    out.MeanSmallestAdjacentGapCm = minimumGap.Valid() ? minimumGap.Mean() : 0.0;
    out.MeanBattleAdjacentPairs = battles.Valid() ? battles.Mean() : 0.0;
    out.MeanCloseBattleAdjacentPairs = closeBattles.Valid() ? closeBattles.Mean() : 0.0;
    out.Valid = out.Frames == window.FrameCount && span.Valid() && minimumGap.Valid() &&
        battles.Valid() && closeBattles.Valid() && out.OfficialClassificationUntouched &&
        out.VehicleControlsUntouched;
    return out;
}
} // namespace latebrake::racecraft::telemetry
