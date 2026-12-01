#pragma once

#include "Racecraft/PhysicalRaceTelemetryReview.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace latebrake::racecraft::telemetry
{
inline constexpr std::size_t TelemetryHistoryCapacity = 512;

enum class HistoryFault : std::uint8_t
{
    None,
    InvalidSettings,
    InvalidFrame,
    StaleFrame,
    LostEpoch,
    LostRoster,
    MissingFrame,
    ClockMismatch,
    DiscontinuousPhysics
};

struct HistoryWindow final
{
    std::size_t BeginOldestIndex = 0;
    std::size_t EndOldestIndex = 0;
    std::size_t FrameCount = 0;
    double BeginClockSeconds = 0.0;
    double EndClockSeconds = 0.0;
    double DurationSeconds = 0.0;
    std::uint64_t BeginFrame = 0;
    std::uint64_t EndFrame = 0;
    bool Valid = false;
};

struct CarHistoryStats final
{
    int Slot = -1;
    std::uint64_t Actor = 0;
    std::size_t Frames = 0;
    double DurationSeconds = 0.0;
    double MeasuredTravelCm = 0.0;
    double TrackProgressCm = 0.0;
    double MeanSpeedCmS = 0.0;
    double MinimumSpeedCmS = std::numeric_limits<double>::infinity();
    double MaximumSpeedCmS = 0.0;
    double SpeedStandardDeviationCmS = 0.0;
    double MeanAccelerationCmS2 = 0.0;
    double MaximumAccelerationCmS2 = 0.0;
    double MeanAbsoluteHeadingRate = 0.0;
    double MaximumAbsoluteHeadingRate = 0.0;
    double MeanThrottle = 0.0;
    double MeanBrake = 0.0;
    double MeanAbsoluteSteering = 0.0;
    double MinimumConfidence = 1.0;
    bool OriginalPhysicsOnly = true;
    bool Valid = false;
};

struct PairHistoryStats final
{
    int FirstSlot = -1;
    int SecondSlot = -1;
    std::uint64_t FirstActor = 0;
    std::uint64_t SecondActor = 0;
    std::size_t Frames = 0;
    double DurationSeconds = 0.0;
    double MinimumCenterDistanceCm = std::numeric_limits<double>::infinity();
    double MinimumLongitudinalClearanceCm = std::numeric_limits<double>::infinity();
    double MinimumLateralClearanceCm = std::numeric_limits<double>::infinity();
    double MinimumTimeToContactSeconds = std::numeric_limits<double>::infinity();
    double MeanAbsoluteForwardSeparationCm = 0.0;
    double MeanAbsoluteLateralSeparationCm = 0.0;
    double MeanClosingSpeedCmS = 0.0;
    double OverlapSeconds = 0.0;
    double NearMissSeconds = 0.0;
    double FollowingWarningSeconds = 0.0;
    double SideBySideSeconds = 0.0;
    std::size_t OverlapFrames = 0;
    std::size_t NearMissFrames = 0;
    std::size_t FollowingWarningFrames = 0;
    std::size_t SideBySideFrames = 0;
    bool StableIdentity = true;
    bool Valid = false;
};

struct FleetHistoryStats final
{
    std::size_t Frames = 0;
    double DurationSeconds = 0.0;
    double MeanFleetSpeedCmS = 0.0;
    double MaximumFleetSpeedCmS = 0.0;
    double MeanFleetSpreadCm = 0.0;
    double MaximumFleetSpreadCm = 0.0;
    double MinimumConfidence = 1.0;
    double NearestCenterDistanceCm = std::numeric_limits<double>::infinity();
    double MinimumTimeToContactSeconds = std::numeric_limits<double>::infinity();
    std::size_t FramesWithOverlap = 0;
    std::size_t FramesWithNearMiss = 0;
    std::size_t FramesWithFollowingWarning = 0;
    std::size_t FramesWithSideBySide = 0;
    std::size_t FramesWithPredictedContact = 0;
    std::array<CarHistoryStats, FleetSize> Cars{};
    std::array<PairHistoryStats, PairCount> Pairs{};
    bool OfficialRaceStateUntouched = true;
    bool EngineControlUntouched = true;
    bool Valid = false;
};

class PhysicalRaceTelemetryHistory final
{
public:
    PhysicalRaceTelemetryHistory() = default;
    PhysicalRaceTelemetryHistory(const PhysicalRaceTelemetryHistory&) = default;
    PhysicalRaceTelemetryHistory& operator=(const PhysicalRaceTelemetryHistory&) = default;

    // Move the large allocation without copying frames, and leave the
    // source in a safe, explicitly empty state.
    PhysicalRaceTelemetryHistory(PhysicalRaceTelemetryHistory&& other) noexcept
        : Settings(other.Settings),
          Buffer(std::move(other.Buffer)),
          Count(std::exchange(other.Count, 0)),
          Next(std::exchange(other.Next, 0)),
          AcceptedFrames(std::exchange(other.AcceptedFrames, 0)),
          RejectedFrames(std::exchange(other.RejectedFrames, 0)),
          EpochResets(std::exchange(other.EpochResets, 0)),
          RosterResets(std::exchange(other.RosterResets, 0)),
          LastFault(std::exchange(other.LastFault, HistoryFault::None))
    {
    }

    PhysicalRaceTelemetryHistory& operator=(PhysicalRaceTelemetryHistory&& other) noexcept
    {
        if (this != &other)
        {
            Settings = other.Settings;
            Buffer = std::move(other.Buffer);
            Count = std::exchange(other.Count, 0);
            Next = std::exchange(other.Next, 0);
            AcceptedFrames = std::exchange(other.AcceptedFrames, 0);
            RejectedFrames = std::exchange(other.RejectedFrames, 0);
            EpochResets = std::exchange(other.EpochResets, 0);
            RosterResets = std::exchange(other.RosterResets, 0);
            LastFault = std::exchange(other.LastFault, HistoryFault::None);
        }
        return *this;
    }

    bool Configure(TelemetrySettings settings = {}) noexcept
    {
        if (!ValidTelemetrySettings(settings))
        {
            return false;
        }
        // A moved-from history has no backing vector until reconfigured.
        // Recover without violating the existing noexcept API contract.
        if (Buffer.size() != TelemetryHistoryCapacity)
        {
            try
            {
                Buffer.resize(TelemetryHistoryCapacity);
            }
            catch (...)
            {
                return false;
            }
        }
        Settings = settings;
        Reset();
        return true;
    }

    void Reset() noexcept
    {
        std::fill(Buffer.begin(), Buffer.end(), ReviewedFrame{});
        Count = 0;
        Next = 0;
        AcceptedFrames = 0;
        RejectedFrames = 0;
        EpochResets = 0;
        RosterResets = 0;
        LastFault = HistoryFault::None;
    }

    HistoryFault Append(const Frame& frame) noexcept
    {
        if (Buffer.size() != TelemetryHistoryCapacity ||
            !ValidTelemetrySettings(Settings))
        {
            return Reject(HistoryFault::InvalidSettings);
        }
        if (!ValidFrame(frame, Settings))
        {
            return Reject(HistoryFault::InvalidFrame);
        }
        if (Count > 0)
        {
            const auto& prior = Latest();
            if (!SameFrameEpoch(prior.Source, frame))
            {
                ClearFrames();
                ++EpochResets;
            }
            else if (!SameRoster(prior.Source, frame))
            {
                ClearFrames();
                ++RosterResets;
                return Reject(HistoryFault::LostRoster);
            }
            else
            {
                const std::uint64_t priorFrame =
                    prior.Source.Cars.front().Identity.Frame;
                const std::uint64_t currentFrame =
                    frame.Cars.front().Identity.Frame;
                if (currentFrame <= priorFrame)
                {
                    return Reject(HistoryFault::StaleFrame);
                }
                if (currentFrame != priorFrame + 1)
                {
                    return Reject(HistoryFault::MissingFrame);
                }
                const double interval =
                    frame.PhysicsClockSeconds - prior.Source.PhysicsClockSeconds;
                if (!Finite(interval) || interval <= 0.0 ||
                    interval > Settings.MaximumFrameSeconds +
                        Settings.MaximumClockSkewSeconds ||
                    std::abs(interval - frame.DeltaSeconds) >
                        Settings.MaximumClockSkewSeconds)
                {
                    return Reject(HistoryFault::ClockMismatch);
                }
                if (!ContiguousFrame(prior.Source, frame, Settings))
                {
                    return Reject(HistoryFault::DiscontinuousPhysics);
                }
            }
        }
        const auto reviewed = ReviewFrame(frame, Settings);
        if (!reviewed.Valid)
        {
            return Reject(HistoryFault::InvalidFrame);
        }
        Buffer[Next] = reviewed;
        Next = (Next + 1) % TelemetryHistoryCapacity;
        Count = std::min(Count + 1, TelemetryHistoryCapacity);
        ++AcceptedFrames;
        LastFault = HistoryFault::None;
        return LastFault;
    }

    [[nodiscard]] std::size_t Size() const noexcept
    {
        return Count;
    }

    [[nodiscard]] bool Empty() const noexcept
    {
        return Count == 0;
    }

    [[nodiscard]] std::uint64_t Accepted() const noexcept
    {
        return AcceptedFrames;
    }

    [[nodiscard]] std::uint64_t Rejected() const noexcept
    {
        return RejectedFrames;
    }

    [[nodiscard]] std::uint64_t EpochResetCount() const noexcept
    {
        return EpochResets;
    }

    [[nodiscard]] std::uint64_t RosterResetCount() const noexcept
    {
        return RosterResets;
    }

    [[nodiscard]] HistoryFault Fault() const noexcept
    {
        return LastFault;
    }

    [[nodiscard]] const TelemetrySettings& GetSettings() const noexcept
    {
        return Settings;
    }

    [[nodiscard]] const ReviewedFrame* OldestFirst(std::size_t index) const noexcept
    {
        if (index >= Count)
        {
            return nullptr;
        }
        return &Buffer[BufferIndex(index)];
    }

    [[nodiscard]] const ReviewedFrame* NewestFirst(std::size_t index) const noexcept
    {
        if (index >= Count)
        {
            return nullptr;
        }
        return OldestFirst(Count - 1 - index);
    }

    [[nodiscard]] const ReviewedFrame* FindFrame(std::uint64_t frameNumber) const noexcept
    {
        if (frameNumber == 0)
        {
            return nullptr;
        }
        for (std::size_t index = 0; index < Count; ++index)
        {
            const auto* frame = OldestFirst(index);
            if (frame && frame->Source.Cars.front().Identity.Frame == frameNumber)
            {
                return frame;
            }
        }
        return nullptr;
    }

    [[nodiscard]] std::optional<InterpolatedFrame> SampleAtClock(
        double clockSeconds) const noexcept
    {
        if (Count == 0 || !Finite(clockSeconds))
        {
            return std::nullopt;
        }
        const auto* oldest = OldestFirst(0);
        const auto* newest = OldestFirst(Count - 1);
        if (!oldest || !newest ||
            clockSeconds < oldest->Source.PhysicsClockSeconds ||
            clockSeconds > newest->Source.PhysicsClockSeconds)
        {
            return std::nullopt;
        }
        if (std::abs(clockSeconds - oldest->Source.PhysicsClockSeconds) <= Epsilon)
        {
            InterpolatedFrame direct;
            direct.Source = oldest->Source;
            direct.Alpha = 0.0;
            direct.EarlierFrame = oldest->Source.Cars.front().Identity.Frame;
            direct.LaterFrame = direct.EarlierFrame;
            direct.Valid = true;
            return direct;
        }
        if (std::abs(clockSeconds - newest->Source.PhysicsClockSeconds) <= Epsilon)
        {
            InterpolatedFrame direct;
            direct.Source = newest->Source;
            direct.Alpha = 1.0;
            direct.EarlierFrame = newest->Source.Cars.front().Identity.Frame;
            direct.LaterFrame = direct.EarlierFrame;
            direct.Valid = true;
            return direct;
        }
        for (std::size_t index = 1; index < Count; ++index)
        {
            const auto* later = OldestFirst(index);
            const auto* earlier = OldestFirst(index - 1);
            if (!later || !earlier)
            {
                continue;
            }
            if (clockSeconds >= earlier->Source.PhysicsClockSeconds &&
                clockSeconds <= later->Source.PhysicsClockSeconds)
            {
                if (std::abs(clockSeconds - earlier->Source.PhysicsClockSeconds) <= Epsilon)
                {
                    InterpolatedFrame direct;
                    direct.Source = earlier->Source;
                    direct.Alpha = 0.0;
                    direct.EarlierFrame = earlier->Source.Cars.front().Identity.Frame;
                    direct.LaterFrame = direct.EarlierFrame;
                    direct.Valid = true;
                    return direct;
                }
                if (std::abs(clockSeconds - later->Source.PhysicsClockSeconds) <= Epsilon)
                {
                    InterpolatedFrame direct;
                    direct.Source = later->Source;
                    direct.Alpha = 1.0;
                    direct.EarlierFrame = later->Source.Cars.front().Identity.Frame;
                    direct.LaterFrame = direct.EarlierFrame;
                    direct.Valid = true;
                    return direct;
                }
                const auto sample = InterpolateFrame(
                    earlier->Source, later->Source, clockSeconds, Settings);
                return sample.Valid ? std::optional<InterpolatedFrame>{sample} :
                    std::nullopt;
            }
        }
        return std::nullopt;
    }

    [[nodiscard]] HistoryWindow WholeWindow() const noexcept
    {
        return WindowByIndices(0, Count > 0 ? Count - 1 : 0);
    }

    [[nodiscard]] HistoryWindow WindowByIndices(std::size_t beginIndex,
                                                std::size_t endIndex) const noexcept
    {
        HistoryWindow out;
        if (Count == 0 || beginIndex > endIndex || endIndex >= Count)
        {
            return out;
        }
        const auto* first = OldestFirst(beginIndex);
        const auto* last = OldestFirst(endIndex);
        if (!first || !last)
        {
            return out;
        }
        out.BeginOldestIndex = beginIndex;
        out.EndOldestIndex = endIndex;
        out.FrameCount = endIndex - beginIndex + 1;
        out.BeginClockSeconds = first->Source.PhysicsClockSeconds;
        out.EndClockSeconds = last->Source.PhysicsClockSeconds;
        out.DurationSeconds = std::max(0.0, out.EndClockSeconds - out.BeginClockSeconds);
        out.BeginFrame = first->Source.Cars.front().Identity.Frame;
        out.EndFrame = last->Source.Cars.front().Identity.Frame;
        out.Valid = out.FrameCount > 0 &&
            out.BeginFrame > 0 && out.EndFrame >= out.BeginFrame &&
            Finite(out.BeginClockSeconds) && Finite(out.EndClockSeconds) &&
            Finite(out.DurationSeconds);
        return out;
    }

    [[nodiscard]] HistoryWindow WindowByClock(double beginClockSeconds,
                                              double endClockSeconds) const noexcept
    {
        HistoryWindow out;
        if (Count == 0 || !Finite(beginClockSeconds) ||
            !Finite(endClockSeconds) || beginClockSeconds > endClockSeconds)
        {
            return out;
        }
        std::optional<std::size_t> beginIndex;
        std::optional<std::size_t> endIndex;
        for (std::size_t index = 0; index < Count; ++index)
        {
            const auto* frame = OldestFirst(index);
            if (!frame)
            {
                continue;
            }
            const double clock = frame->Source.PhysicsClockSeconds;
            if (!beginIndex && clock >= beginClockSeconds)
            {
                beginIndex = index;
            }
            if (clock <= endClockSeconds)
            {
                endIndex = index;
            }
        }
        if (!beginIndex || !endIndex || *beginIndex > *endIndex)
        {
            return out;
        }
        return WindowByIndices(*beginIndex, *endIndex);
    }

    [[nodiscard]] CarHistoryStats AnalyzeCar(int slot,
                                             HistoryWindow window) const noexcept
    {
        CarHistoryStats out;
        if (!window.Valid || slot < 0 || slot >= FleetSize ||
            window.EndOldestIndex >= Count)
        {
            return out;
        }
        out.Slot = slot;
        const auto firstIndex = window.BeginOldestIndex;
        const auto lastIndex = window.EndOldestIndex;
        const auto* firstFrame = OldestFirst(firstIndex);
        if (!firstFrame)
        {
            return out;
        }
        out.Actor = firstFrame->Source.Cars[static_cast<std::size_t>(slot)].Identity.Actor;
        WeightedStats speed;
        WeightedStats acceleration;
        WeightedStats headingRate;
        WeightedStats throttle;
        WeightedStats brake;
        WeightedStats steering;
        out.MinimumConfidence = 1.0;
        for (std::size_t index = firstIndex; index <= lastIndex; ++index)
        {
            const auto* reviewed = OldestFirst(index);
            if (!reviewed || !reviewed->Valid)
            {
                return {};
            }
            const auto& car = reviewed->Source.Cars[static_cast<std::size_t>(slot)];
            if (car.Identity.Actor != out.Actor)
            {
                return {};
            }
            const double weight = reviewed->Source.DeltaSeconds;
            if (!speed.Observe(Length(car.VelocityCmS), weight) ||
                !throttle.Observe(car.Throttle, weight) ||
                !brake.Observe(car.Brake, weight) ||
                !steering.Observe(std::abs(car.Steering), weight))
            {
                return {};
            }
            out.MinimumConfidence = std::min(out.MinimumConfidence, car.SensorConfidence);
            out.OriginalPhysicsOnly = out.OriginalPhysicsOnly &&
                car.OriginalCollisionBody && car.OriginalPavement &&
                car.LiveVelocityQualified &&
                !reviewed->Source.EngineCommandIssuedByObserver;
            ++out.Frames;
            if (index > firstIndex)
            {
                const auto* previous = OldestFirst(index - 1);
                if (!previous)
                {
                    return {};
                }
                const auto delta = ReviewFrameDelta(
                    previous->Source, reviewed->Source, Settings);
                if (!delta.Valid)
                {
                    return {};
                }
                out.MeasuredTravelCm += delta.TravelCm[static_cast<std::size_t>(slot)];
                out.TrackProgressCm += delta.TrackProgressCm[static_cast<std::size_t>(slot)];
                const double interval = delta.IntervalSeconds;
                if (!acceleration.Observe(
                        delta.AccelerationCmS2[static_cast<std::size_t>(slot)], interval) ||
                    !headingRate.Observe(
                        std::abs(delta.HeadingRateRadiansPerSecond[static_cast<std::size_t>(slot)]),
                        interval))
                {
                    return {};
                }
                out.DurationSeconds += interval;
            }
        }
        if (!speed.Valid() || !throttle.Valid() || !brake.Valid() || !steering.Valid())
        {
            return {};
        }
        out.MeanSpeedCmS = speed.Mean();
        out.MinimumSpeedCmS = speed.Minimum;
        out.MaximumSpeedCmS = speed.Maximum;
        out.SpeedStandardDeviationCmS = speed.StandardDeviation();
        out.MeanAccelerationCmS2 = acceleration.Valid() ? acceleration.Mean() : 0.0;
        out.MaximumAccelerationCmS2 = acceleration.Valid() ? acceleration.Maximum : 0.0;
        out.MeanAbsoluteHeadingRate = headingRate.Valid() ? headingRate.Mean() : 0.0;
        out.MaximumAbsoluteHeadingRate = headingRate.Valid() ? headingRate.Maximum : 0.0;
        out.MeanThrottle = throttle.Mean();
        out.MeanBrake = brake.Mean();
        out.MeanAbsoluteSteering = steering.Mean();
        out.Valid = out.Frames == window.FrameCount && out.Actor != 0 &&
            Finite(out.DurationSeconds) && Finite(out.MeasuredTravelCm) &&
            Finite(out.TrackProgressCm) && Finite(out.MeanSpeedCmS) &&
            Finite(out.MinimumSpeedCmS) && Finite(out.MaximumSpeedCmS) &&
            Finite(out.SpeedStandardDeviationCmS) &&
            Finite(out.MeanAccelerationCmS2) &&
            Finite(out.MaximumAccelerationCmS2) &&
            Finite(out.MeanAbsoluteHeadingRate) &&
            Finite(out.MaximumAbsoluteHeadingRate) &&
            Finite(out.MeanThrottle) && Finite(out.MeanBrake) &&
            Finite(out.MeanAbsoluteSteering) && Finite(out.MinimumConfidence);
        return out;
    }

    [[nodiscard]] PairHistoryStats AnalyzePair(int firstSlot,
                                               int secondSlot,
                                               HistoryWindow window) const noexcept
    {
        PairHistoryStats out;
        const int pairIndex = PairIndex(firstSlot, secondSlot);
        if (!window.Valid || pairIndex < 0 || window.EndOldestIndex >= Count)
        {
            return out;
        }
        if (firstSlot > secondSlot)
        {
            std::swap(firstSlot, secondSlot);
        }
        out.FirstSlot = firstSlot;
        out.SecondSlot = secondSlot;
        WeightedStats forward;
        WeightedStats lateral;
        WeightedStats closing;
        for (std::size_t index = window.BeginOldestIndex;
             index <= window.EndOldestIndex; ++index)
        {
            const auto* reviewed = OldestFirst(index);
            if (!reviewed || !reviewed->Valid)
            {
                return {};
            }
            const auto& pair = reviewed->Pairs[static_cast<std::size_t>(pairIndex)];
            if (!pair.Valid)
            {
                return {};
            }
            if (out.Frames == 0)
            {
                out.FirstActor = pair.FirstActor;
                out.SecondActor = pair.SecondActor;
            }
            else if (pair.FirstActor != out.FirstActor ||
                     pair.SecondActor != out.SecondActor)
            {
                out.StableIdentity = false;
            }
            const double weight = reviewed->Source.DeltaSeconds;
            if (!forward.Observe(std::abs(pair.ForwardSeparationCm), weight) ||
                !lateral.Observe(std::abs(pair.LateralSeparationCm), weight) ||
                !closing.Observe(pair.ClosingSpeedCmS, weight))
            {
                return {};
            }
            out.MinimumCenterDistanceCm =
                std::min(out.MinimumCenterDistanceCm, pair.CenterDistanceCm);
            out.MinimumLongitudinalClearanceCm =
                std::min(out.MinimumLongitudinalClearanceCm,
                         pair.LongitudinalClearanceCm);
            out.MinimumLateralClearanceCm =
                std::min(out.MinimumLateralClearanceCm,
                         pair.LateralClearanceCm);
            if (Finite(pair.TimeToContactSeconds))
            {
                out.MinimumTimeToContactSeconds =
                    std::min(out.MinimumTimeToContactSeconds,
                             pair.TimeToContactSeconds);
            }
            if (pair.Overlapping)
            {
                ++out.OverlapFrames;
                out.OverlapSeconds += weight;
            }
            if (pair.NearMiss)
            {
                ++out.NearMissFrames;
                out.NearMissSeconds += weight;
            }
            if (pair.FollowingGapWarning)
            {
                ++out.FollowingWarningFrames;
                out.FollowingWarningSeconds += weight;
            }
            if (pair.SideBySide)
            {
                ++out.SideBySideFrames;
                out.SideBySideSeconds += weight;
            }
            ++out.Frames;
            out.DurationSeconds += weight;
        }
        out.MeanAbsoluteForwardSeparationCm = forward.Valid() ? forward.Mean() : 0.0;
        out.MeanAbsoluteLateralSeparationCm = lateral.Valid() ? lateral.Mean() : 0.0;
        out.MeanClosingSpeedCmS = closing.Valid() ? closing.Mean() : 0.0;
        out.Valid = out.Frames == window.FrameCount &&
            out.FirstActor != 0 && out.SecondActor != 0 &&
            out.StableIdentity &&
            Finite(out.DurationSeconds) &&
            Finite(out.MinimumCenterDistanceCm) &&
            Finite(out.MinimumLongitudinalClearanceCm) &&
            Finite(out.MinimumLateralClearanceCm) &&
            Finite(out.MeanAbsoluteForwardSeparationCm) &&
            Finite(out.MeanAbsoluteLateralSeparationCm) &&
            Finite(out.MeanClosingSpeedCmS) &&
            Finite(out.OverlapSeconds) && Finite(out.NearMissSeconds) &&
            Finite(out.FollowingWarningSeconds) && Finite(out.SideBySideSeconds);
        return out;
    }

    [[nodiscard]] FleetHistoryStats AnalyzeFleet(HistoryWindow window) const noexcept
    {
        FleetHistoryStats out;
        if (!window.Valid || window.EndOldestIndex >= Count)
        {
            return out;
        }
        WeightedStats fleetSpeed;
        WeightedStats spread;
        for (std::size_t index = window.BeginOldestIndex;
             index <= window.EndOldestIndex; ++index)
        {
            const auto* reviewed = OldestFirst(index);
            if (!reviewed || !reviewed->Valid)
            {
                return {};
            }
            const double weight = reviewed->Source.DeltaSeconds;
            if (!fleetSpeed.Observe(reviewed->MeanSpeedCmS, weight) ||
                !spread.Observe(reviewed->FleetSpreadCm, weight))
            {
                return {};
            }
            out.MinimumConfidence =
                std::min(out.MinimumConfidence, reviewed->MinimumConfidence);
            out.MaximumFleetSpeedCmS =
                std::max(out.MaximumFleetSpeedCmS, reviewed->MaximumSpeedCmS);
            out.NearestCenterDistanceCm =
                std::min(out.NearestCenterDistanceCm,
                         reviewed->NearestCenterDistanceCm);
            if (Finite(reviewed->MinimumTimeToContactSeconds))
            {
                out.MinimumTimeToContactSeconds =
                    std::min(out.MinimumTimeToContactSeconds,
                             reviewed->MinimumTimeToContactSeconds);
            }
            out.FramesWithOverlap += reviewed->OverlappingPairs > 0 ? 1U : 0U;
            out.FramesWithNearMiss += reviewed->NearMissPairs > 0 ? 1U : 0U;
            out.FramesWithFollowingWarning +=
                reviewed->FollowingGapWarnings > 0 ? 1U : 0U;
            out.FramesWithSideBySide += reviewed->SideBySidePairs > 0 ? 1U : 0U;
            out.FramesWithPredictedContact +=
                reviewed->PredictedContactPairs > 0 ? 1U : 0U;
            out.OfficialRaceStateUntouched = out.OfficialRaceStateUntouched &&
                !reviewed->Source.OfficialRaceResultModifiedByObserver;
            out.EngineControlUntouched = out.EngineControlUntouched &&
                !reviewed->Source.EngineCommandIssuedByObserver;
            ++out.Frames;
        }
        out.DurationSeconds = window.DurationSeconds;
        out.MeanFleetSpeedCmS = fleetSpeed.Valid() ? fleetSpeed.Mean() : 0.0;
        out.MeanFleetSpreadCm = spread.Valid() ? spread.Mean() : 0.0;
        out.MaximumFleetSpreadCm = spread.Valid() ? spread.Maximum : 0.0;
        for (int slot = 0; slot < FleetSize; ++slot)
        {
            out.Cars[static_cast<std::size_t>(slot)] = AnalyzeCar(slot, window);
            if (!out.Cars[static_cast<std::size_t>(slot)].Valid)
            {
                return {};
            }
        }
        int pair = 0;
        for (int first = 0; first < FleetSize; ++first)
        {
            for (int second = first + 1; second < FleetSize; ++second)
            {
                out.Pairs[static_cast<std::size_t>(pair)] =
                    AnalyzePair(first, second, window);
                if (!out.Pairs[static_cast<std::size_t>(pair)].Valid)
                {
                    return {};
                }
                ++pair;
            }
        }
        out.Valid = out.Frames == window.FrameCount &&
            pair == PairCount && out.OfficialRaceStateUntouched &&
            out.EngineControlUntouched && Finite(out.DurationSeconds) &&
            Finite(out.MeanFleetSpeedCmS) &&
            Finite(out.MaximumFleetSpeedCmS) &&
            Finite(out.MeanFleetSpreadCm) &&
            Finite(out.MaximumFleetSpreadCm) &&
            Finite(out.MinimumConfidence) &&
            Finite(out.NearestCenterDistanceCm);
        return out;
    }

private:
    [[nodiscard]] std::size_t BufferIndex(std::size_t oldestIndex) const noexcept
    {
        const std::size_t oldest =
            (Next + TelemetryHistoryCapacity - Count) % TelemetryHistoryCapacity;
        return (oldest + oldestIndex) % TelemetryHistoryCapacity;
    }

    [[nodiscard]] const ReviewedFrame& Latest() const noexcept
    {
        const std::size_t index =
            (Next + TelemetryHistoryCapacity - 1) % TelemetryHistoryCapacity;
        return Buffer[index];
    }

    void ClearFrames() noexcept
    {
        std::fill(Buffer.begin(), Buffer.end(), ReviewedFrame{});
        Count = 0;
        Next = 0;
    }

    HistoryFault Reject(HistoryFault fault) noexcept
    {
        ++RejectedFrames;
        LastFault = fault;
        return fault;
    }

    TelemetrySettings Settings{};
    // Keep 512 reviewed frames off the small Windows thread stack.
    // std::vector also preserves independent deep copies and cheap moves.
    std::vector<ReviewedFrame> Buffer =
        std::vector<ReviewedFrame>(TelemetryHistoryCapacity);
    std::size_t Count = 0;
    std::size_t Next = 0;
    std::uint64_t AcceptedFrames = 0;
    std::uint64_t RejectedFrames = 0;
    std::uint64_t EpochResets = 0;
    std::uint64_t RosterResets = 0;
    HistoryFault LastFault = HistoryFault::None;
};

} // namespace latebrake::racecraft::telemetry
