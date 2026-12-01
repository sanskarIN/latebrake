#pragma once

#include "Racecraft/PhysicalRaceTelemetryHistory.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::racecraft::telemetry
{
struct PaceTrendSettings final
{
    std::size_t MinimumFrames = 9;
    double StrongTrendSpeedDeltaCmS = 300.0;
    double MildTrendSpeedDeltaCmS = 100.0;
    double MaximumUsefulSpeedCv = 1.0;
};

inline bool ValidPaceTrendSettings(const PaceTrendSettings& settings) noexcept
{
    return settings.MinimumFrames >= 6 &&
        Finite(settings.StrongTrendSpeedDeltaCmS) &&
        settings.StrongTrendSpeedDeltaCmS > 0.0 &&
        Finite(settings.MildTrendSpeedDeltaCmS) &&
        settings.MildTrendSpeedDeltaCmS > 0.0 &&
        settings.MildTrendSpeedDeltaCmS <= settings.StrongTrendSpeedDeltaCmS &&
        Finite(settings.MaximumUsefulSpeedCv) &&
        settings.MaximumUsefulSpeedCv > 0.0;
}

enum class PaceTrendDirection : std::uint8_t
{
    Stronger,
    SlightlyStronger,
    Stable,
    SlightlyWeaker,
    Weaker
};

struct PaceSegment final
{
    std::size_t Frames = 0;
    double DurationSeconds = 0.0;
    double MeanSpeedCmS = 0.0;
    double MaximumSpeedCmS = 0.0;
    double MeanAccelerationCmS2 = 0.0;
    double TrackProgressCm = 0.0;
    double MeanThrottle = 0.0;
    double MeanBrake = 0.0;
    double MeanSteeringMagnitude = 0.0;
    bool OriginalPhysicsOnly = true;
    bool Valid = false;
};

struct CarPaceTrend final
{
    int Slot = -1;
    std::uint64_t Actor = 0;
    std::array<PaceSegment, 3> Segments{};
    PaceTrendDirection Direction = PaceTrendDirection::Stable;
    double FirstToLastMeanSpeedDeltaCmS = 0.0;
    double FirstToLastProgressRateDeltaCmS = 0.0;
    double WholeWindowSpeedCv = 0.0;
    double WholeWindowMeanSpeedCmS = 0.0;
    double WholeWindowTrackProgressCm = 0.0;
    bool OriginalPhysicsOnly = true;
    bool OfficialRacePositionUntouched = true;
    bool VehicleControlsUntouched = true;
    bool Valid = false;
};

inline PaceTrendDirection ClassifyPaceTrend(double speedDelta,
                                            PaceTrendSettings settings) noexcept
{
    if (speedDelta >= settings.StrongTrendSpeedDeltaCmS)
    {
        return PaceTrendDirection::Stronger;
    }
    if (speedDelta >= settings.MildTrendSpeedDeltaCmS)
    {
        return PaceTrendDirection::SlightlyStronger;
    }
    if (speedDelta <= -settings.StrongTrendSpeedDeltaCmS)
    {
        return PaceTrendDirection::Weaker;
    }
    if (speedDelta <= -settings.MildTrendSpeedDeltaCmS)
    {
        return PaceTrendDirection::SlightlyWeaker;
    }
    return PaceTrendDirection::Stable;
}

inline PaceSegment AnalyzePaceSegment(const PhysicalRaceTelemetryHistory& history,
                                      int slot,
                                      std::size_t beginIndex,
                                      std::size_t endIndex) noexcept
{
    PaceSegment out;
    if (slot < 0 || slot >= FleetSize || beginIndex > endIndex ||
        endIndex >= history.Size())
    {
        return out;
    }
    const auto window = history.WindowByIndices(beginIndex, endIndex);
    if (!window.Valid)
    {
        return out;
    }
    const auto stats = history.AnalyzeCar(slot, window);
    if (!stats.Valid)
    {
        return out;
    }
    out.Frames = stats.Frames;
    out.DurationSeconds = stats.DurationSeconds;
    out.MeanSpeedCmS = stats.MeanSpeedCmS;
    out.MaximumSpeedCmS = stats.MaximumSpeedCmS;
    out.MeanAccelerationCmS2 = stats.MeanAccelerationCmS2;
    out.TrackProgressCm = stats.TrackProgressCm;
    out.MeanThrottle = stats.MeanThrottle;
    out.MeanBrake = stats.MeanBrake;
    out.MeanSteeringMagnitude = stats.MeanAbsoluteSteering;
    out.OriginalPhysicsOnly = stats.OriginalPhysicsOnly;
    out.Valid = out.Frames > 0 && Finite(out.MeanSpeedCmS) &&
        Finite(out.MaximumSpeedCmS) && Finite(out.MeanAccelerationCmS2) &&
        Finite(out.TrackProgressCm) && out.OriginalPhysicsOnly;
    return out;
}

inline CarPaceTrend AnalyzeCarPaceTrend(const PhysicalRaceTelemetryHistory& history,
                                        int slot,
                                        HistoryWindow window,
                                        PaceTrendSettings settings = {}) noexcept
{
    CarPaceTrend out;
    if (!ValidPaceTrendSettings(settings) || slot < 0 || slot >= FleetSize ||
        !window.Valid || window.FrameCount < settings.MinimumFrames ||
        window.EndOldestIndex >= history.Size())
    {
        return out;
    }
    const std::size_t count = window.FrameCount;
    const std::size_t firstCount = count / 3;
    const std::size_t secondCount = count / 3;
    const std::size_t firstBegin = window.BeginOldestIndex;
    const std::size_t firstEnd = firstBegin + firstCount - 1;
    const std::size_t secondBegin = firstEnd + 1;
    const std::size_t secondEnd = secondBegin + secondCount - 1;
    const std::size_t thirdBegin = secondEnd + 1;
    const std::size_t thirdEnd = window.EndOldestIndex;
    out.Segments[0] = AnalyzePaceSegment(history, slot, firstBegin, firstEnd);
    out.Segments[1] = AnalyzePaceSegment(history, slot, secondBegin, secondEnd);
    out.Segments[2] = AnalyzePaceSegment(history, slot, thirdBegin, thirdEnd);
    if (!out.Segments[0].Valid || !out.Segments[1].Valid || !out.Segments[2].Valid)
    {
        return {};
    }
    const auto whole = history.AnalyzeCar(slot, window);
    if (!whole.Valid)
    {
        return {};
    }
    const auto* first = history.OldestFirst(window.BeginOldestIndex);
    if (!first)
    {
        return {};
    }
    out.Slot = slot;
    out.Actor = first->Source.Cars[static_cast<std::size_t>(slot)].Identity.Actor;
    out.FirstToLastMeanSpeedDeltaCmS =
        out.Segments[2].MeanSpeedCmS - out.Segments[0].MeanSpeedCmS;
    const auto progressRate = [](const PaceSegment& segment) noexcept
    {
        return segment.DurationSeconds > Epsilon ?
            segment.TrackProgressCm / segment.DurationSeconds : segment.MeanSpeedCmS;
    };
    out.FirstToLastProgressRateDeltaCmS =
        progressRate(out.Segments[2]) - progressRate(out.Segments[0]);
    out.WholeWindowMeanSpeedCmS = whole.MeanSpeedCmS;
    out.WholeWindowTrackProgressCm = whole.TrackProgressCm;
    out.WholeWindowSpeedCv = whole.MeanSpeedCmS > Epsilon ?
        whole.SpeedStandardDeviationCmS / whole.MeanSpeedCmS : 0.0;
    out.Direction = ClassifyPaceTrend(out.FirstToLastMeanSpeedDeltaCmS, settings);
    out.OriginalPhysicsOnly = whole.OriginalPhysicsOnly;
    out.Valid = out.Actor != 0 && Finite(out.FirstToLastMeanSpeedDeltaCmS) &&
        Finite(out.FirstToLastProgressRateDeltaCmS) &&
        Finite(out.WholeWindowSpeedCv) &&
        out.WholeWindowSpeedCv <= settings.MaximumUsefulSpeedCv &&
        out.OriginalPhysicsOnly && out.OfficialRacePositionUntouched &&
        out.VehicleControlsUntouched;
    return out;
}

struct FleetPaceTrend final
{
    std::array<CarPaceTrend, FleetSize> Cars{};
    int StrongerCars = 0;
    int WeakerCars = 0;
    int StableCars = 0;
    int FastestMeanSpeedSlot = -1;
    int LargestImprovementSlot = -1;
    int LargestDropSlot = -1;
    double FastestMeanSpeedCmS = 0.0;
    double LargestImprovementCmS = 0.0;
    double LargestDropCmS = 0.0;
    double MeanFleetTrendCmS = 0.0;
    bool OfficialClassificationUntouched = true;
    bool VehicleControlsUntouched = true;
    bool Valid = false;
};

inline FleetPaceTrend AnalyzeFleetPaceTrend(const PhysicalRaceTelemetryHistory& history,
                                            HistoryWindow window,
                                            PaceTrendSettings settings = {}) noexcept
{
    FleetPaceTrend out;
    if (!ValidPaceTrendSettings(settings) || !window.Valid ||
        window.FrameCount < settings.MinimumFrames)
    {
        return out;
    }
    double trendSum = 0.0;
    double bestImprovement = -std::numeric_limits<double>::infinity();
    double worstImprovement = std::numeric_limits<double>::infinity();
    for (int slot = 0; slot < FleetSize; ++slot)
    {
        auto trend = AnalyzeCarPaceTrend(history, slot, window, settings);
        if (!trend.Valid)
        {
            return {};
        }
        out.Cars[static_cast<std::size_t>(slot)] = trend;
        trendSum += trend.FirstToLastMeanSpeedDeltaCmS;
        if (trend.WholeWindowMeanSpeedCmS > out.FastestMeanSpeedCmS)
        {
            out.FastestMeanSpeedCmS = trend.WholeWindowMeanSpeedCmS;
            out.FastestMeanSpeedSlot = slot;
        }
        if (trend.FirstToLastMeanSpeedDeltaCmS > bestImprovement)
        {
            bestImprovement = trend.FirstToLastMeanSpeedDeltaCmS;
            out.LargestImprovementCmS = bestImprovement;
            out.LargestImprovementSlot = slot;
        }
        if (trend.FirstToLastMeanSpeedDeltaCmS < worstImprovement)
        {
            worstImprovement = trend.FirstToLastMeanSpeedDeltaCmS;
            out.LargestDropCmS = worstImprovement;
            out.LargestDropSlot = slot;
        }
        switch (trend.Direction)
        {
        case PaceTrendDirection::Stronger:
        case PaceTrendDirection::SlightlyStronger:
            ++out.StrongerCars;
            break;
        case PaceTrendDirection::Weaker:
        case PaceTrendDirection::SlightlyWeaker:
            ++out.WeakerCars;
            break;
        case PaceTrendDirection::Stable:
            ++out.StableCars;
            break;
        }
    }
    out.MeanFleetTrendCmS = trendSum / static_cast<double>(FleetSize);
    out.Valid = out.FastestMeanSpeedSlot >= 0 &&
        out.LargestImprovementSlot >= 0 && out.LargestDropSlot >= 0 &&
        out.StrongerCars + out.WeakerCars + out.StableCars == FleetSize &&
        Finite(out.MeanFleetTrendCmS) && out.OfficialClassificationUntouched &&
        out.VehicleControlsUntouched;
    return out;
}
} // namespace latebrake::racecraft::telemetry
