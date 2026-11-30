#pragma once

#include "Racecraft/PhysicalRaceTelemetryHistory.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::racecraft::telemetry
{
enum class TelemetryQualityLevel : std::uint8_t
{
    Excellent,
    Good,
    Marginal,
    Rejected
};

enum class TelemetryQualityReason : std::uint16_t
{
    None = 0,
    LowConfidence = 1u << 0,
    UnevenFrameTiming = 1u << 1,
    HighAcceleration = 1u << 2,
    HighHeadingRate = 1u << 3,
    RoadEdgeProximity = 1u << 4,
    SourceNotOriginal = 1u << 5,
    ShortWindow = 1u << 6
};

inline TelemetryQualityReason operator|(TelemetryQualityReason a,
                                        TelemetryQualityReason b) noexcept
{
    return static_cast<TelemetryQualityReason>(
        static_cast<std::uint16_t>(a) | static_cast<std::uint16_t>(b));
}

inline TelemetryQualityReason& operator|=(TelemetryQualityReason& a,
                                         TelemetryQualityReason b) noexcept
{
    a = a | b;
    return a;
}

inline bool HasTelemetryQualityReason(TelemetryQualityReason mask,
                                      TelemetryQualityReason reason) noexcept
{
    return (static_cast<std::uint16_t>(mask) &
            static_cast<std::uint16_t>(reason)) != 0;
}

struct TelemetryQualitySettings final
{
    double ExcellentConfidence = 0.98;
    double GoodConfidence = 0.90;
    double MaximumGoodFrameJitterSeconds = 0.005;
    double MaximumMarginalFrameJitterSeconds = 0.02;
    double GoodAccelerationCmS2 = 4500.0;
    double MarginalAccelerationCmS2 = 7500.0;
    double GoodHeadingRateRadS = 4.0;
    double MarginalHeadingRateRadS = 8.0;
    double RoadEdgeWatchFraction = 0.85;
    std::size_t MinimumFrames = 8;
};

inline bool ValidTelemetryQualitySettings(const TelemetryQualitySettings& settings) noexcept
{
    return Finite(settings.ExcellentConfidence) &&
        settings.ExcellentConfidence > 0.0 && settings.ExcellentConfidence <= 1.0 &&
        Finite(settings.GoodConfidence) && settings.GoodConfidence > 0.0 &&
        settings.GoodConfidence <= settings.ExcellentConfidence &&
        Finite(settings.MaximumGoodFrameJitterSeconds) &&
        settings.MaximumGoodFrameJitterSeconds >= 0.0 &&
        Finite(settings.MaximumMarginalFrameJitterSeconds) &&
        settings.MaximumMarginalFrameJitterSeconds >= settings.MaximumGoodFrameJitterSeconds &&
        Finite(settings.GoodAccelerationCmS2) && settings.GoodAccelerationCmS2 > 0.0 &&
        Finite(settings.MarginalAccelerationCmS2) &&
        settings.MarginalAccelerationCmS2 >= settings.GoodAccelerationCmS2 &&
        Finite(settings.GoodHeadingRateRadS) && settings.GoodHeadingRateRadS > 0.0 &&
        Finite(settings.MarginalHeadingRateRadS) &&
        settings.MarginalHeadingRateRadS >= settings.GoodHeadingRateRadS &&
        Finite(settings.RoadEdgeWatchFraction) &&
        settings.RoadEdgeWatchFraction > 0.0 && settings.RoadEdgeWatchFraction <= 1.0 &&
        settings.MinimumFrames >= 2;
}

struct CarTelemetryQuality final
{
    int Slot = -1;
    std::uint64_t Actor = 0;
    TelemetryQualityLevel Level = TelemetryQualityLevel::Rejected;
    TelemetryQualityReason Reasons = TelemetryQualityReason::None;
    double Score = 0.0;
    double MinimumConfidence = 0.0;
    double MaximumAccelerationCmS2 = 0.0;
    double MaximumHeadingRateRadS = 0.0;
    double MaximumRoadEdgeFraction = 0.0;
    bool OriginalPhysicsOnly = false;
    bool Valid = false;
};

struct SessionTelemetryQuality final
{
    std::array<CarTelemetryQuality, FleetSize> Cars{};
    TelemetryQualityLevel Level = TelemetryQualityLevel::Rejected;
    TelemetryQualityReason Reasons = TelemetryQualityReason::None;
    std::size_t Frames = 0;
    double DurationSeconds = 0.0;
    double MeanScore = 0.0;
    double MinimumScore = 0.0;
    double MeanFrameIntervalSeconds = 0.0;
    double MaximumFrameJitterSeconds = 0.0;
    double MinimumConfidence = 0.0;
    bool StableRoster = false;
    bool ContinuousFrames = false;
    bool OriginalPhysicsOnly = false;
    bool ObserverReadOnly = true;
    bool Valid = false;
};

inline TelemetryQualityLevel WorseTelemetryQuality(TelemetryQualityLevel a,
                                                   TelemetryQualityLevel b) noexcept
{
    return static_cast<int>(a) >= static_cast<int>(b) ? a : b;
}

inline CarTelemetryQuality AnalyzeCarTelemetryQuality(
    const PhysicalRaceTelemetryHistory& history,
    int slot,
    HistoryWindow window,
    TelemetryQualitySettings settings = {}) noexcept
{
    CarTelemetryQuality out;
    if (!ValidTelemetryQualitySettings(settings) || slot < 0 || slot >= FleetSize ||
        !window.Valid || window.FrameCount < settings.MinimumFrames ||
        window.EndOldestIndex >= history.Size())
    {
        out.Reasons |= TelemetryQualityReason::ShortWindow;
        return out;
    }
    const auto stats = history.AnalyzeCar(slot, window);
    if (!stats.Valid)
    {
        return out;
    }
    const auto* first = history.OldestFirst(window.BeginOldestIndex);
    if (!first)
    {
        return out;
    }
    out.Slot = slot;
    out.Actor = first->Source.Cars[static_cast<std::size_t>(slot)].Identity.Actor;
    out.MinimumConfidence = stats.MinimumConfidence;
    out.MaximumAccelerationCmS2 = stats.MaximumAccelerationCmS2;
    out.MaximumHeadingRateRadS = stats.MaximumAbsoluteHeadingRate;
    out.OriginalPhysicsOnly = stats.OriginalPhysicsOnly;
    double edge = 0.0;
    for (std::size_t index = window.BeginOldestIndex;
         index <= window.EndOldestIndex; ++index)
    {
        const auto* frame = history.OldestFirst(index);
        if (!frame)
        {
            return {};
        }
        const auto& car = frame->Source.Cars[static_cast<std::size_t>(slot)];
        const double roadLimit = history.GetSettings().MaximumRoadLateralOffsetCm;
        if (roadLimit > Epsilon)
        {
            edge = std::max(edge,
                std::abs(car.TrackLateralOffsetCm) / roadLimit);
        }
    }
    out.MaximumRoadEdgeFraction = edge;
    double score = 100.0;
    if (out.MinimumConfidence < settings.GoodConfidence)
    {
        score -= 25.0;
        out.Reasons |= TelemetryQualityReason::LowConfidence;
    }
    else if (out.MinimumConfidence < settings.ExcellentConfidence)
    {
        score -= 8.0;
        out.Reasons |= TelemetryQualityReason::LowConfidence;
    }
    if (out.MaximumAccelerationCmS2 > settings.MarginalAccelerationCmS2)
    {
        score -= 25.0;
        out.Reasons |= TelemetryQualityReason::HighAcceleration;
    }
    else if (out.MaximumAccelerationCmS2 > settings.GoodAccelerationCmS2)
    {
        score -= 10.0;
        out.Reasons |= TelemetryQualityReason::HighAcceleration;
    }
    if (out.MaximumHeadingRateRadS > settings.MarginalHeadingRateRadS)
    {
        score -= 20.0;
        out.Reasons |= TelemetryQualityReason::HighHeadingRate;
    }
    else if (out.MaximumHeadingRateRadS > settings.GoodHeadingRateRadS)
    {
        score -= 8.0;
        out.Reasons |= TelemetryQualityReason::HighHeadingRate;
    }
    if (out.MaximumRoadEdgeFraction >= settings.RoadEdgeWatchFraction)
    {
        score -= 5.0;
        out.Reasons |= TelemetryQualityReason::RoadEdgeProximity;
    }
    if (!out.OriginalPhysicsOnly)
    {
        score = 0.0;
        out.Reasons |= TelemetryQualityReason::SourceNotOriginal;
    }
    out.Score = Clamp(score, 0.0, 100.0);
    if (!out.OriginalPhysicsOnly || out.Score < 50.0)
    {
        out.Level = TelemetryQualityLevel::Rejected;
    }
    else if (out.Score < 75.0)
    {
        out.Level = TelemetryQualityLevel::Marginal;
    }
    else if (out.Score < 92.0)
    {
        out.Level = TelemetryQualityLevel::Good;
    }
    else
    {
        out.Level = TelemetryQualityLevel::Excellent;
    }
    out.Valid = out.Actor != 0 && Finite(out.Score) &&
        Finite(out.MaximumRoadEdgeFraction) && out.OriginalPhysicsOnly;
    return out;
}

inline SessionTelemetryQuality AnalyzeSessionTelemetryQuality(
    const PhysicalRaceTelemetryHistory& history,
    HistoryWindow window,
    TelemetryQualitySettings settings = {}) noexcept
{
    SessionTelemetryQuality out;
    if (!ValidTelemetryQualitySettings(settings) || !window.Valid ||
        window.FrameCount < settings.MinimumFrames ||
        window.EndOldestIndex >= history.Size())
    {
        out.Reasons |= TelemetryQualityReason::ShortWindow;
        return out;
    }
    out.Frames = window.FrameCount;
    out.DurationSeconds = window.DurationSeconds;
    out.Level = TelemetryQualityLevel::Excellent;
    out.MinimumScore = 100.0;
    out.MinimumConfidence = 1.0;
    double scoreSum = 0.0;
    for (int slot = 0; slot < FleetSize; ++slot)
    {
        const auto quality = AnalyzeCarTelemetryQuality(history, slot, window, settings);
        if (!quality.Valid)
        {
            return {};
        }
        out.Cars[static_cast<std::size_t>(slot)] = quality;
        out.Level = WorseTelemetryQuality(out.Level, quality.Level);
        out.Reasons |= quality.Reasons;
        scoreSum += quality.Score;
        out.MinimumScore = std::min(out.MinimumScore, quality.Score);
        out.MinimumConfidence = std::min(out.MinimumConfidence, quality.MinimumConfidence);
    }
    RunningStats intervals;
    std::array<std::uint64_t, FleetSize> roster{};
    bool haveRoster = false;
    out.StableRoster = true;
    out.ContinuousFrames = true;
    out.OriginalPhysicsOnly = true;
    std::uint64_t priorFrame = 0;
    double priorClock = 0.0;
    for (std::size_t index = window.BeginOldestIndex;
         index <= window.EndOldestIndex; ++index)
    {
        const auto* frame = history.OldestFirst(index);
        if (!frame)
        {
            return {};
        }
        const auto currentRoster = ActorRoster(frame->Source);
        if (!haveRoster)
        {
            roster = currentRoster;
            haveRoster = true;
        }
        else
        {
            out.StableRoster = out.StableRoster && currentRoster == roster;
        }
        for (const auto& car : frame->Source.Cars)
        {
            out.OriginalPhysicsOnly = out.OriginalPhysicsOnly &&
                car.OriginalCollisionBody && car.OriginalPavement &&
                car.LiveVelocityQualified;
        }
        const auto currentFrame = frame->Source.Cars.front().Identity.Frame;
        if (priorFrame != 0)
        {
            out.ContinuousFrames = out.ContinuousFrames && currentFrame == priorFrame + 1;
            const double interval = frame->Source.PhysicsClockSeconds - priorClock;
            intervals.Observe(interval);
        }
        priorFrame = currentFrame;
        priorClock = frame->Source.PhysicsClockSeconds;
    }
    out.MeanFrameIntervalSeconds = intervals.Valid() ? intervals.Mean : 0.0;
    if (intervals.Valid())
    {
        for (std::size_t index = window.BeginOldestIndex + 1;
             index <= window.EndOldestIndex; ++index)
        {
            const auto* current = history.OldestFirst(index);
            const auto* previous = history.OldestFirst(index - 1);
            if (!current || !previous)
            {
                return {};
            }
            const double interval = current->Source.PhysicsClockSeconds -
                previous->Source.PhysicsClockSeconds;
            out.MaximumFrameJitterSeconds = std::max(out.MaximumFrameJitterSeconds,
                std::abs(interval - out.MeanFrameIntervalSeconds));
        }
    }
    if (out.MaximumFrameJitterSeconds > settings.MaximumMarginalFrameJitterSeconds)
    {
        out.Level = WorseTelemetryQuality(out.Level, TelemetryQualityLevel::Marginal);
        out.Reasons |= TelemetryQualityReason::UnevenFrameTiming;
    }
    else if (out.MaximumFrameJitterSeconds > settings.MaximumGoodFrameJitterSeconds)
    {
        out.Level = WorseTelemetryQuality(out.Level, TelemetryQualityLevel::Good);
        out.Reasons |= TelemetryQualityReason::UnevenFrameTiming;
    }
    if (!out.OriginalPhysicsOnly)
    {
        out.Level = TelemetryQualityLevel::Rejected;
        out.Reasons |= TelemetryQualityReason::SourceNotOriginal;
    }
    out.MeanScore = scoreSum / static_cast<double>(FleetSize);
    out.Valid = out.Frames == window.FrameCount && out.StableRoster &&
        out.ContinuousFrames && out.OriginalPhysicsOnly &&
        Finite(out.MeanScore) && Finite(out.MinimumScore) &&
        out.ObserverReadOnly;
    return out;
}
} // namespace latebrake::racecraft::telemetry
