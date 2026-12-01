#pragma once

#include "Racecraft/PhysicalRaceTelemetryHistory.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::racecraft::telemetry
{
struct ConsistencySettings final
{
    std::size_t MinimumFrames = 12;
    double SpeedCoefficientWatch = 0.18;
    double SpeedCoefficientPoor = 0.35;
    double AccelerationStdDevWatchCmS2 = 1400.0;
    double AccelerationStdDevPoorCmS2 = 2800.0;
    double HeadingRateStdDevWatchRadS = 1.2;
    double HeadingRateStdDevPoorRadS = 2.5;
    double ThrottleDeltaWatch = 0.25;
    double ThrottleDeltaPoor = 0.45;
    double BrakeDeltaWatch = 0.25;
    double BrakeDeltaPoor = 0.45;
    double SteeringDeltaWatch = 0.30;
    double SteeringDeltaPoor = 0.55;
};

inline bool ValidConsistencySettings(const ConsistencySettings& settings) noexcept
{
    return settings.MinimumFrames >= 3 &&
        settings.MinimumFrames <= TelemetryHistoryCapacity &&
        Finite(settings.SpeedCoefficientWatch) &&
        settings.SpeedCoefficientWatch >= 0.0 &&
        Finite(settings.SpeedCoefficientPoor) &&
        settings.SpeedCoefficientPoor >= settings.SpeedCoefficientWatch &&
        Finite(settings.AccelerationStdDevWatchCmS2) &&
        settings.AccelerationStdDevWatchCmS2 >= 0.0 &&
        Finite(settings.AccelerationStdDevPoorCmS2) &&
        settings.AccelerationStdDevPoorCmS2 >=
            settings.AccelerationStdDevWatchCmS2 &&
        Finite(settings.HeadingRateStdDevWatchRadS) &&
        settings.HeadingRateStdDevWatchRadS >= 0.0 &&
        Finite(settings.HeadingRateStdDevPoorRadS) &&
        settings.HeadingRateStdDevPoorRadS >=
            settings.HeadingRateStdDevWatchRadS &&
        Finite(settings.ThrottleDeltaWatch) &&
        settings.ThrottleDeltaWatch >= 0.0 &&
        Finite(settings.ThrottleDeltaPoor) &&
        settings.ThrottleDeltaPoor >= settings.ThrottleDeltaWatch &&
        Finite(settings.BrakeDeltaWatch) &&
        settings.BrakeDeltaWatch >= 0.0 &&
        Finite(settings.BrakeDeltaPoor) &&
        settings.BrakeDeltaPoor >= settings.BrakeDeltaWatch &&
        Finite(settings.SteeringDeltaWatch) &&
        settings.SteeringDeltaWatch >= 0.0 &&
        Finite(settings.SteeringDeltaPoor) &&
        settings.SteeringDeltaPoor >= settings.SteeringDeltaWatch;
}

enum class ConsistencyGrade : std::uint8_t
{
    Excellent,
    Stable,
    Variable,
    Poor,
    Invalid
};

struct CarConsistency final
{
    int Slot = -1;
    std::uint64_t Actor = 0;
    ConsistencyGrade Grade = ConsistencyGrade::Invalid;
    double SpeedMeanCmS = 0.0;
    double SpeedStdDevCmS = 0.0;
    double SpeedCoefficientOfVariation = 0.0;
    double AccelerationMeanCmS2 = 0.0;
    double AccelerationStdDevCmS2 = 0.0;
    double HeadingRateMeanRadS = 0.0;
    double HeadingRateStdDevRadS = 0.0;
    double MeanThrottleDelta = 0.0;
    double MeanBrakeDelta = 0.0;
    double MeanSteeringDelta = 0.0;
    double MaximumThrottleDelta = 0.0;
    double MaximumBrakeDelta = 0.0;
    double MaximumSteeringDelta = 0.0;
    std::size_t Frames = 0;
    bool OriginalPhysicsOnly = false;
    bool Valid = false;
};

inline int ConsistencyPenalty(double value,
                              double watch,
                              double poor) noexcept
{
    if (!Finite(value))
    {
        return 3;
    }
    if (value >= poor)
    {
        return 3;
    }
    if (value >= watch)
    {
        return 2;
    }
    if (watch > Epsilon && value >= watch * 0.60)
    {
        return 1;
    }
    return 0;
}

inline ConsistencyGrade GradeFromPenalty(int penalty) noexcept
{
    if (penalty <= 0)
    {
        return ConsistencyGrade::Excellent;
    }
    if (penalty <= 2)
    {
        return ConsistencyGrade::Stable;
    }
    if (penalty <= 5)
    {
        return ConsistencyGrade::Variable;
    }
    return ConsistencyGrade::Poor;
}

inline CarConsistency AnalyzeCarConsistency(
    const PhysicalRaceTelemetryHistory& history,
    int slot,
    HistoryWindow window,
    const ConsistencySettings& settings = {}) noexcept
{
    CarConsistency out;
    if (!ValidConsistencySettings(settings) || !window.Valid ||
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
    RunningStats speed;
    RunningStats acceleration;
    RunningStats headingRate;
    RunningStats throttleDelta;
    RunningStats brakeDelta;
    RunningStats steeringDelta;
    bool first = true;
    CarSample previous{};
    for (std::size_t index = window.BeginOldestIndex;
         index <= window.EndOldestIndex; ++index)
    {
        const auto* frame = history.OldestFirst(index);
        if (!frame)
        {
            return {};
        }
        const auto& car = frame->Source.Cars[static_cast<std::size_t>(slot)];
        if (!speed.Observe(Length(car.VelocityCmS)))
        {
            return {};
        }
        if (!first)
        {
            const auto* priorFrame = history.OldestFirst(index - 1);
            if (!priorFrame)
            {
                return {};
            }
            const auto delta = ReviewFrameDelta(
                priorFrame->Source, frame->Source, history.GetSettings());
            if (!delta.Valid ||
                !acceleration.Observe(
                    delta.AccelerationCmS2[static_cast<std::size_t>(slot)]) ||
                !headingRate.Observe(
                    std::abs(delta.HeadingRateRadiansPerSecond[
                        static_cast<std::size_t>(slot)])) ||
                !throttleDelta.Observe(std::abs(car.Throttle - previous.Throttle)) ||
                !brakeDelta.Observe(std::abs(car.Brake - previous.Brake)) ||
                !steeringDelta.Observe(std::abs(car.Steering - previous.Steering)))
            {
                return {};
            }
        }
        previous = car;
        first = false;
        ++out.Frames;
    }
    out.Slot = slot;
    out.Actor = stats.Actor;
    out.SpeedMeanCmS = speed.Mean;
    out.SpeedStdDevCmS = speed.StandardDeviation();
    out.SpeedCoefficientOfVariation = out.SpeedMeanCmS > Epsilon ?
        out.SpeedStdDevCmS / out.SpeedMeanCmS : 0.0;
    out.AccelerationMeanCmS2 = acceleration.Valid() ? acceleration.Mean : 0.0;
    out.AccelerationStdDevCmS2 = acceleration.Valid() ?
        acceleration.StandardDeviation() : 0.0;
    out.HeadingRateMeanRadS = headingRate.Valid() ? headingRate.Mean : 0.0;
    out.HeadingRateStdDevRadS = headingRate.Valid() ?
        headingRate.StandardDeviation() : 0.0;
    out.MeanThrottleDelta = throttleDelta.Valid() ? throttleDelta.Mean : 0.0;
    out.MeanBrakeDelta = brakeDelta.Valid() ? brakeDelta.Mean : 0.0;
    out.MeanSteeringDelta = steeringDelta.Valid() ? steeringDelta.Mean : 0.0;
    out.MaximumThrottleDelta = throttleDelta.Valid() ? throttleDelta.Maximum : 0.0;
    out.MaximumBrakeDelta = brakeDelta.Valid() ? brakeDelta.Maximum : 0.0;
    out.MaximumSteeringDelta = steeringDelta.Valid() ? steeringDelta.Maximum : 0.0;
    int penalty = 0;
    penalty += ConsistencyPenalty(out.SpeedCoefficientOfVariation,
        settings.SpeedCoefficientWatch, settings.SpeedCoefficientPoor);
    penalty += ConsistencyPenalty(out.AccelerationStdDevCmS2,
        settings.AccelerationStdDevWatchCmS2,
        settings.AccelerationStdDevPoorCmS2);
    penalty += ConsistencyPenalty(out.HeadingRateStdDevRadS,
        settings.HeadingRateStdDevWatchRadS,
        settings.HeadingRateStdDevPoorRadS);
    penalty += ConsistencyPenalty(out.MeanThrottleDelta,
        settings.ThrottleDeltaWatch, settings.ThrottleDeltaPoor);
    penalty += ConsistencyPenalty(out.MeanBrakeDelta,
        settings.BrakeDeltaWatch, settings.BrakeDeltaPoor);
    penalty += ConsistencyPenalty(out.MeanSteeringDelta,
        settings.SteeringDeltaWatch, settings.SteeringDeltaPoor);
    out.Grade = GradeFromPenalty(penalty);
    out.OriginalPhysicsOnly = stats.OriginalPhysicsOnly;
    out.Valid = out.Frames == window.FrameCount && out.Actor != 0 &&
        out.OriginalPhysicsOnly && out.Grade != ConsistencyGrade::Invalid &&
        Finite(out.SpeedMeanCmS) && Finite(out.SpeedStdDevCmS) &&
        Finite(out.SpeedCoefficientOfVariation) &&
        Finite(out.AccelerationMeanCmS2) &&
        Finite(out.AccelerationStdDevCmS2) &&
        Finite(out.HeadingRateMeanRadS) &&
        Finite(out.HeadingRateStdDevRadS) &&
        Finite(out.MeanThrottleDelta) && Finite(out.MeanBrakeDelta) &&
        Finite(out.MeanSteeringDelta) && Finite(out.MaximumThrottleDelta) &&
        Finite(out.MaximumBrakeDelta) && Finite(out.MaximumSteeringDelta);
    return out;
}

struct FleetConsistency final
{
    std::array<CarConsistency, FleetSize> Cars{};
    ConsistencyGrade WorstGrade = ConsistencyGrade::Invalid;
    double MeanSpeedCoefficientOfVariation = 0.0;
    double MeanAccelerationStdDevCmS2 = 0.0;
    double MeanHeadingRateStdDevRadS = 0.0;
    int ExcellentCars = 0;
    int StableCars = 0;
    int VariableCars = 0;
    int PoorCars = 0;
    bool ObserverReadOnly = true;
    bool Valid = false;
};

inline FleetConsistency AnalyzeFleetConsistency(
    const PhysicalRaceTelemetryHistory& history,
    HistoryWindow window,
    const ConsistencySettings& settings = {}) noexcept
{
    FleetConsistency out;
    if (!ValidConsistencySettings(settings) || !window.Valid ||
        window.FrameCount < settings.MinimumFrames)
    {
        return out;
    }
    double speedCv = 0.0;
    double acceleration = 0.0;
    double heading = 0.0;
    int worst = 0;
    for (int slot = 0; slot < FleetSize; ++slot)
    {
        auto car = AnalyzeCarConsistency(history, slot, window, settings);
        if (!car.Valid)
        {
            return {};
        }
        out.Cars[static_cast<std::size_t>(slot)] = car;
        speedCv += car.SpeedCoefficientOfVariation;
        acceleration += car.AccelerationStdDevCmS2;
        heading += car.HeadingRateStdDevRadS;
        const int grade = static_cast<int>(car.Grade);
        worst = std::max(worst, grade);
        switch (car.Grade)
        {
        case ConsistencyGrade::Excellent:
            ++out.ExcellentCars;
            break;
        case ConsistencyGrade::Stable:
            ++out.StableCars;
            break;
        case ConsistencyGrade::Variable:
            ++out.VariableCars;
            break;
        case ConsistencyGrade::Poor:
            ++out.PoorCars;
            break;
        case ConsistencyGrade::Invalid:
            return {};
        }
    }
    out.WorstGrade = static_cast<ConsistencyGrade>(worst);
    out.MeanSpeedCoefficientOfVariation = speedCv / static_cast<double>(FleetSize);
    out.MeanAccelerationStdDevCmS2 = acceleration / static_cast<double>(FleetSize);
    out.MeanHeadingRateStdDevRadS = heading / static_cast<double>(FleetSize);
    const auto fleet = history.AnalyzeFleet(window);
    out.ObserverReadOnly = fleet.Valid && fleet.EngineControlUntouched &&
        fleet.OfficialRaceStateUntouched;
    out.Valid = out.ObserverReadOnly && out.WorstGrade != ConsistencyGrade::Invalid &&
        Finite(out.MeanSpeedCoefficientOfVariation) &&
        Finite(out.MeanAccelerationStdDevCmS2) &&
        Finite(out.MeanHeadingRateStdDevRadS);
    return out;
}

} // namespace latebrake::racecraft::telemetry
