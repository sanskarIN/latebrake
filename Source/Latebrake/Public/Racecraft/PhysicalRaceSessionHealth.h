#pragma once

#include "Racecraft/PhysicalRaceTelemetryHistory.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::racecraft::telemetry
{
enum class HealthLevel : std::uint8_t
{
    Healthy,
    Watch,
    Degraded,
    Invalid
};

enum class HealthReason : std::uint16_t
{
    None = 0,
    LowConfidence = 1u << 0,
    HighFrameJitter = 1u << 1,
    HighAcceleration = 1u << 2,
    HighHeadingRate = 1u << 3,
    RoadEdgeExposure = 1u << 4,
    FrequentContact = 1u << 5,
    FrequentNearMiss = 1u << 6,
    HighControlOscillation = 1u << 7,
    SparseHistory = 1u << 8,
    UnstableRoster = 1u << 9,
    ClockContinuityRisk = 1u << 10
};

inline HealthReason operator|(HealthReason a, HealthReason b) noexcept
{
    return static_cast<HealthReason>(
        static_cast<std::uint16_t>(a) | static_cast<std::uint16_t>(b));
}

inline HealthReason& operator|=(HealthReason& a, HealthReason b) noexcept
{
    a = a | b;
    return a;
}

inline bool HasHealthReason(HealthReason mask, HealthReason reason) noexcept
{
    return (static_cast<std::uint16_t>(mask) &
            static_cast<std::uint16_t>(reason)) != 0;
}

struct HealthSettings final
{
    double WatchConfidence = 0.90;
    double DegradedConfidence = 0.84;
    double WatchFrameJitterSeconds = 0.012;
    double DegradedFrameJitterSeconds = 0.025;
    double WatchAccelerationCmS2 = 6000.0;
    double DegradedAccelerationCmS2 = 8000.0;
    double WatchHeadingRateRadS = 5.5;
    double DegradedHeadingRateRadS = 8.0;
    double RoadEdgeFractionWatch = 0.78;
    double RoadEdgeFractionDegraded = 0.92;
    double ContactFrameRatioWatch = 0.04;
    double ContactFrameRatioDegraded = 0.12;
    double NearMissFrameRatioWatch = 0.12;
    double NearMissFrameRatioDegraded = 0.28;
    double SteeringOscillationWatchPerSecond = 4.0;
    double SteeringOscillationDegradedPerSecond = 8.0;
    std::size_t MinimumFrames = 8;
};

inline bool ValidHealthSettings(const HealthSettings& settings) noexcept
{
    return Finite(settings.WatchConfidence) &&
        settings.WatchConfidence > 0.0 && settings.WatchConfidence <= 1.0 &&
        Finite(settings.DegradedConfidence) &&
        settings.DegradedConfidence > 0.0 &&
        settings.DegradedConfidence <= settings.WatchConfidence &&
        Finite(settings.WatchFrameJitterSeconds) &&
        settings.WatchFrameJitterSeconds >= 0.0 &&
        Finite(settings.DegradedFrameJitterSeconds) &&
        settings.DegradedFrameJitterSeconds >= settings.WatchFrameJitterSeconds &&
        Finite(settings.WatchAccelerationCmS2) &&
        settings.WatchAccelerationCmS2 > 0.0 &&
        Finite(settings.DegradedAccelerationCmS2) &&
        settings.DegradedAccelerationCmS2 >= settings.WatchAccelerationCmS2 &&
        Finite(settings.WatchHeadingRateRadS) &&
        settings.WatchHeadingRateRadS > 0.0 &&
        Finite(settings.DegradedHeadingRateRadS) &&
        settings.DegradedHeadingRateRadS >= settings.WatchHeadingRateRadS &&
        Finite(settings.RoadEdgeFractionWatch) &&
        settings.RoadEdgeFractionWatch >= 0.0 &&
        settings.RoadEdgeFractionWatch <= 1.0 &&
        Finite(settings.RoadEdgeFractionDegraded) &&
        settings.RoadEdgeFractionDegraded >= settings.RoadEdgeFractionWatch &&
        settings.RoadEdgeFractionDegraded <= 1.0 &&
        Finite(settings.ContactFrameRatioWatch) &&
        settings.ContactFrameRatioWatch >= 0.0 &&
        Finite(settings.ContactFrameRatioDegraded) &&
        settings.ContactFrameRatioDegraded >= settings.ContactFrameRatioWatch &&
        settings.ContactFrameRatioDegraded <= 1.0 &&
        Finite(settings.NearMissFrameRatioWatch) &&
        settings.NearMissFrameRatioWatch >= 0.0 &&
        Finite(settings.NearMissFrameRatioDegraded) &&
        settings.NearMissFrameRatioDegraded >= settings.NearMissFrameRatioWatch &&
        settings.NearMissFrameRatioDegraded <= 1.0 &&
        Finite(settings.SteeringOscillationWatchPerSecond) &&
        settings.SteeringOscillationWatchPerSecond >= 0.0 &&
        Finite(settings.SteeringOscillationDegradedPerSecond) &&
        settings.SteeringOscillationDegradedPerSecond >=
            settings.SteeringOscillationWatchPerSecond &&
        settings.MinimumFrames >= 2 &&
        settings.MinimumFrames <= TelemetryHistoryCapacity;
}

struct CarHealth final
{
    int Slot = -1;
    std::uint64_t Actor = 0;
    HealthLevel Level = HealthLevel::Invalid;
    HealthReason Reasons = HealthReason::None;
    double MinimumConfidence = 0.0;
    double MaximumAccelerationCmS2 = 0.0;
    double MaximumHeadingRateRadS = 0.0;
    double MaximumRoadEdgeFraction = 0.0;
    double SteeringOscillationsPerSecond = 0.0;
    std::uint64_t SteeringDirectionChanges = 0;
    bool OriginalPhysicsOnly = false;
    bool Valid = false;
};

struct SessionHealth final
{
    HealthLevel Level = HealthLevel::Invalid;
    HealthReason Reasons = HealthReason::None;
    std::size_t Frames = 0;
    double DurationSeconds = 0.0;
    double MeanFrameSeconds = 0.0;
    double FrameJitterSeconds = 0.0;
    double MaximumFrameSeconds = 0.0;
    double MinimumConfidence = 0.0;
    double ContactFrameRatio = 0.0;
    double NearMissFrameRatio = 0.0;
    std::array<CarHealth, FleetSize> Cars{};
    std::uint64_t HistoryRejectedFrames = 0;
    std::uint64_t RosterResets = 0;
    std::uint64_t EpochResets = 0;
    bool ObserverReadOnly = true;
    bool Valid = false;
};

inline HealthLevel Worse(HealthLevel a, HealthLevel b) noexcept
{
    return static_cast<int>(a) >= static_cast<int>(b) ? a : b;
}

inline HealthLevel LevelFromThreshold(double value,
                                      double watch,
                                      double degraded) noexcept
{
    if (!Finite(value))
    {
        return HealthLevel::Invalid;
    }
    if (value >= degraded)
    {
        return HealthLevel::Degraded;
    }
    if (value >= watch)
    {
        return HealthLevel::Watch;
    }
    return HealthLevel::Healthy;
}

inline HealthLevel LevelFromLowThreshold(double value,
                                         double watch,
                                         double degraded) noexcept
{
    if (!Finite(value))
    {
        return HealthLevel::Invalid;
    }
    if (value <= degraded)
    {
        return HealthLevel::Degraded;
    }
    if (value <= watch)
    {
        return HealthLevel::Watch;
    }
    return HealthLevel::Healthy;
}

inline CarHealth AnalyzeCarHealth(const PhysicalRaceTelemetryHistory& history,
                                  int slot,
                                  HistoryWindow window,
                                  const HealthSettings& settings = {}) noexcept
{
    CarHealth out;
    if (!ValidHealthSettings(settings) || !window.Valid ||
        slot < 0 || slot >= FleetSize ||
        window.FrameCount < settings.MinimumFrames)
    {
        return out;
    }
    const auto stats = history.AnalyzeCar(slot, window);
    if (!stats.Valid)
    {
        return out;
    }
    out.Slot = slot;
    out.Actor = stats.Actor;
    out.MinimumConfidence = stats.MinimumConfidence;
    out.MaximumAccelerationCmS2 = stats.MaximumAccelerationCmS2;
    out.MaximumHeadingRateRadS = stats.MaximumAbsoluteHeadingRate;
    out.OriginalPhysicsOnly = stats.OriginalPhysicsOnly;
    int priorSteeringSign = 0;
    bool hasPriorSign = false;
    for (std::size_t index = window.BeginOldestIndex;
         index <= window.EndOldestIndex; ++index)
    {
        const auto* frame = history.OldestFirst(index);
        if (!frame)
        {
            return {};
        }
        const auto& car = frame->Source.Cars[static_cast<std::size_t>(slot)];
        const double edgeFraction = std::abs(car.TrackLateralOffsetCm) /
            history.GetSettings().MaximumRoadLateralOffsetCm;
        out.MaximumRoadEdgeFraction = std::max(out.MaximumRoadEdgeFraction, edgeFraction);
        const int sign = car.Steering > 0.08 ? 1 : (car.Steering < -0.08 ? -1 : 0);
        if (sign != 0)
        {
            if (hasPriorSign && sign != priorSteeringSign)
            {
                ++out.SteeringDirectionChanges;
            }
            priorSteeringSign = sign;
            hasPriorSign = true;
        }
    }
    out.SteeringOscillationsPerSecond = window.DurationSeconds > Epsilon ?
        static_cast<double>(out.SteeringDirectionChanges) / window.DurationSeconds : 0.0;
    out.Level = HealthLevel::Healthy;
    const auto confidenceLevel = LevelFromLowThreshold(
        out.MinimumConfidence, settings.WatchConfidence,
        settings.DegradedConfidence);
    if (confidenceLevel != HealthLevel::Healthy)
    {
        out.Level = Worse(out.Level, confidenceLevel);
        out.Reasons |= HealthReason::LowConfidence;
    }
    const auto accelerationLevel = LevelFromThreshold(
        out.MaximumAccelerationCmS2, settings.WatchAccelerationCmS2,
        settings.DegradedAccelerationCmS2);
    if (accelerationLevel != HealthLevel::Healthy)
    {
        out.Level = Worse(out.Level, accelerationLevel);
        out.Reasons |= HealthReason::HighAcceleration;
    }
    const auto headingLevel = LevelFromThreshold(
        out.MaximumHeadingRateRadS, settings.WatchHeadingRateRadS,
        settings.DegradedHeadingRateRadS);
    if (headingLevel != HealthLevel::Healthy)
    {
        out.Level = Worse(out.Level, headingLevel);
        out.Reasons |= HealthReason::HighHeadingRate;
    }
    const auto edgeLevel = LevelFromThreshold(
        out.MaximumRoadEdgeFraction, settings.RoadEdgeFractionWatch,
        settings.RoadEdgeFractionDegraded);
    if (edgeLevel != HealthLevel::Healthy)
    {
        out.Level = Worse(out.Level, edgeLevel);
        out.Reasons |= HealthReason::RoadEdgeExposure;
    }
    const auto oscillationLevel = LevelFromThreshold(
        out.SteeringOscillationsPerSecond,
        settings.SteeringOscillationWatchPerSecond,
        settings.SteeringOscillationDegradedPerSecond);
    if (oscillationLevel != HealthLevel::Healthy)
    {
        out.Level = Worse(out.Level, oscillationLevel);
        out.Reasons |= HealthReason::HighControlOscillation;
    }
    if (!out.OriginalPhysicsOnly)
    {
        out.Level = HealthLevel::Invalid;
    }
    out.Valid = out.Actor != 0 && out.Level != HealthLevel::Invalid &&
        Finite(out.MinimumConfidence) &&
        Finite(out.MaximumAccelerationCmS2) &&
        Finite(out.MaximumHeadingRateRadS) &&
        Finite(out.MaximumRoadEdgeFraction) &&
        Finite(out.SteeringOscillationsPerSecond);
    return out;
}

inline SessionHealth AnalyzeSessionHealth(const PhysicalRaceTelemetryHistory& history,
                                          HistoryWindow window,
                                          const HealthSettings& settings = {}) noexcept
{
    SessionHealth out;
    if (!ValidHealthSettings(settings) || !window.Valid ||
        window.FrameCount < settings.MinimumFrames)
    {
        return out;
    }
    const auto fleet = history.AnalyzeFleet(window);
    if (!fleet.Valid)
    {
        return out;
    }
    RunningStats frameDurations;
    for (std::size_t index = window.BeginOldestIndex;
         index <= window.EndOldestIndex; ++index)
    {
        const auto* frame = history.OldestFirst(index);
        if (!frame || !frameDurations.Observe(frame->Source.DeltaSeconds))
        {
            return {};
        }
    }
    out.Level = HealthLevel::Healthy;
    out.Frames = window.FrameCount;
    out.DurationSeconds = window.DurationSeconds;
    out.MeanFrameSeconds = frameDurations.Mean;
    out.FrameJitterSeconds = frameDurations.StandardDeviation();
    out.MaximumFrameSeconds = frameDurations.Maximum;
    out.MinimumConfidence = fleet.MinimumConfidence;
    out.ContactFrameRatio = static_cast<double>(fleet.FramesWithOverlap) /
        static_cast<double>(fleet.Frames);
    out.NearMissFrameRatio = static_cast<double>(fleet.FramesWithNearMiss) /
        static_cast<double>(fleet.Frames);
    out.HistoryRejectedFrames = history.Rejected();
    out.RosterResets = history.RosterResetCount();
    out.EpochResets = history.EpochResetCount();
    const auto jitterLevel = LevelFromThreshold(
        out.FrameJitterSeconds, settings.WatchFrameJitterSeconds,
        settings.DegradedFrameJitterSeconds);
    if (jitterLevel != HealthLevel::Healthy)
    {
        out.Level = Worse(out.Level, jitterLevel);
        out.Reasons |= HealthReason::HighFrameJitter;
    }
    const auto contactLevel = LevelFromThreshold(
        out.ContactFrameRatio, settings.ContactFrameRatioWatch,
        settings.ContactFrameRatioDegraded);
    if (contactLevel != HealthLevel::Healthy)
    {
        out.Level = Worse(out.Level, contactLevel);
        out.Reasons |= HealthReason::FrequentContact;
    }
    const auto nearMissLevel = LevelFromThreshold(
        out.NearMissFrameRatio, settings.NearMissFrameRatioWatch,
        settings.NearMissFrameRatioDegraded);
    if (nearMissLevel != HealthLevel::Healthy)
    {
        out.Level = Worse(out.Level, nearMissLevel);
        out.Reasons |= HealthReason::FrequentNearMiss;
    }
    const auto confidenceLevel = LevelFromLowThreshold(
        out.MinimumConfidence, settings.WatchConfidence,
        settings.DegradedConfidence);
    if (confidenceLevel != HealthLevel::Healthy)
    {
        out.Level = Worse(out.Level, confidenceLevel);
        out.Reasons |= HealthReason::LowConfidence;
    }
    if (history.RosterResetCount() > 0)
    {
        out.Level = Worse(out.Level, HealthLevel::Watch);
        out.Reasons |= HealthReason::UnstableRoster;
    }
    if (history.Rejected() > 0)
    {
        out.Level = Worse(out.Level, HealthLevel::Watch);
        out.Reasons |= HealthReason::ClockContinuityRisk;
    }
    for (int slot = 0; slot < FleetSize; ++slot)
    {
        out.Cars[static_cast<std::size_t>(slot)] =
            AnalyzeCarHealth(history, slot, window, settings);
        const auto& car = out.Cars[static_cast<std::size_t>(slot)];
        if (!car.Valid)
        {
            return {};
        }
        out.Level = Worse(out.Level, car.Level);
        out.Reasons |= car.Reasons;
    }
    out.ObserverReadOnly = fleet.OfficialRaceStateUntouched &&
        fleet.EngineControlUntouched;
    out.Valid = out.Frames == window.FrameCount && out.ObserverReadOnly &&
        Finite(out.DurationSeconds) && Finite(out.MeanFrameSeconds) &&
        Finite(out.FrameJitterSeconds) && Finite(out.MaximumFrameSeconds) &&
        Finite(out.MinimumConfidence) && Finite(out.ContactFrameRatio) &&
        Finite(out.NearMissFrameRatio) && out.Level != HealthLevel::Invalid;
    return out;
}

} // namespace latebrake::racecraft::telemetry
