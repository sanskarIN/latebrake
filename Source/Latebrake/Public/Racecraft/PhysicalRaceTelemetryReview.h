#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>

namespace latebrake::racecraft::telemetry
{
inline constexpr int FleetSize = 6;
inline constexpr int PairCount = FleetSize * (FleetSize - 1) / 2;
inline constexpr double Pi = 3.1415926535897932384626433832795;
inline constexpr double Epsilon = 1.0e-9;

struct Vec2 final
{
    double X = 0.0;
    double Y = 0.0;
};

inline bool Finite(double value) noexcept
{
    return std::isfinite(value);
}

inline bool Finite(Vec2 value) noexcept
{
    return Finite(value.X) && Finite(value.Y);
}

inline Vec2 operator+(Vec2 a, Vec2 b) noexcept
{
    return {a.X + b.X, a.Y + b.Y};
}

inline Vec2 operator-(Vec2 a, Vec2 b) noexcept
{
    return {a.X - b.X, a.Y - b.Y};
}

inline Vec2 operator*(Vec2 a, double scalar) noexcept
{
    return {a.X * scalar, a.Y * scalar};
}

inline Vec2 operator/(Vec2 a, double scalar) noexcept
{
    return std::abs(scalar) > Epsilon ? Vec2{a.X / scalar, a.Y / scalar} : Vec2{};
}

inline double Dot(Vec2 a, Vec2 b) noexcept
{
    return a.X * b.X + a.Y * b.Y;
}

inline double Cross(Vec2 a, Vec2 b) noexcept
{
    return a.X * b.Y - a.Y * b.X;
}

inline double LengthSquared(Vec2 value) noexcept
{
    return Dot(value, value);
}

inline double Length(Vec2 value) noexcept
{
    return std::sqrt(std::max(0.0, LengthSquared(value)));
}

inline double Distance(Vec2 a, Vec2 b) noexcept
{
    return Length(a - b);
}

inline Vec2 Normalize(Vec2 value) noexcept
{
    const double length = Length(value);
    return length > Epsilon ? value / length : Vec2{};
}

inline Vec2 HeadingVector(double radians) noexcept
{
    return {std::cos(radians), std::sin(radians)};
}

inline double Clamp(double value, double minimum, double maximum) noexcept
{
    return std::clamp(value, minimum, maximum);
}

inline double NormalizeAngle(double radians) noexcept
{
    if (!Finite(radians))
    {
        return 0.0;
    }
    // Repeated subtraction can fail to change very large finite doubles:
    // their ULP exceeds a full turn, creating an unbounded loop.
    const double wrapped = std::remainder(radians, 2.0 * Pi);
    // Preserve historical signed seam behavior for odd pi multiples.
    if (wrapped == -Pi && radians > 0.0)
    {
        return Pi;
    }
    if (wrapped == Pi && radians < 0.0)
    {
        return -Pi;
    }
    return wrapped;
}

inline double AngleDelta(double from, double to) noexcept
{
    return NormalizeAngle(to - from);
}

inline double Lerp(double from, double to, double alpha) noexcept
{
    return from + (to - from) * Clamp(alpha, 0.0, 1.0);
}

inline Vec2 Lerp(Vec2 from, Vec2 to, double alpha) noexcept
{
    return {Lerp(from.X, to.X, alpha), Lerp(from.Y, to.Y, alpha)};
}

inline double LerpAngle(double from, double to, double alpha) noexcept
{
    return NormalizeAngle(from + AngleDelta(from, to) * Clamp(alpha, 0.0, 1.0));
}

struct TelemetrySettings final
{
    double MaximumFrameSeconds = 0.125;
    double MaximumClockSkewSeconds = 0.020;
    double MaximumVehicleSpeedCmS = 22000.0;
    double MaximumVehicleAccelerationCmS2 = 9000.0;
    double MaximumVehicleTravelAllowanceCm = 120.0;
    double MaximumHeadingRateRadiansPerSecond = 10.0;
    double MinimumConfidence = 0.80;
    double MaximumRoadLateralOffsetCm = 2000.0;
    double MinimumHalfLengthCm = 50.0;
    double MaximumHalfLengthCm = 600.0;
    double MinimumHalfWidthCm = 30.0;
    double MaximumHalfWidthCm = 350.0;
    double NearMissLongitudinalClearanceCm = 260.0;
    double NearMissLateralClearanceCm = 140.0;
    double FollowingGapWarningCm = 650.0;
    double SideBySideLongitudinalCm = 450.0;
    double SideBySideLateralCm = 500.0;
    double MinimumPassLateralSeparationCm = 80.0;
    double MinimumClosingSpeedCmS = 20.0;
};

inline bool ValidTelemetrySettings(const TelemetrySettings& settings) noexcept
{
    return Finite(settings.MaximumFrameSeconds) &&
        settings.MaximumFrameSeconds > 0.0 &&
        settings.MaximumFrameSeconds <= 1.0 &&
        Finite(settings.MaximumClockSkewSeconds) &&
        settings.MaximumClockSkewSeconds >= 0.0 &&
        settings.MaximumClockSkewSeconds <= settings.MaximumFrameSeconds &&
        Finite(settings.MaximumVehicleSpeedCmS) &&
        settings.MaximumVehicleSpeedCmS > 0.0 &&
        Finite(settings.MaximumVehicleAccelerationCmS2) &&
        settings.MaximumVehicleAccelerationCmS2 > 0.0 &&
        Finite(settings.MaximumVehicleTravelAllowanceCm) &&
        settings.MaximumVehicleTravelAllowanceCm >= 0.0 &&
        Finite(settings.MaximumHeadingRateRadiansPerSecond) &&
        settings.MaximumHeadingRateRadiansPerSecond > 0.0 &&
        Finite(settings.MinimumConfidence) &&
        settings.MinimumConfidence > 0.0 &&
        settings.MinimumConfidence <= 1.0 &&
        Finite(settings.MaximumRoadLateralOffsetCm) &&
        settings.MaximumRoadLateralOffsetCm > 0.0 &&
        Finite(settings.MinimumHalfLengthCm) &&
        Finite(settings.MaximumHalfLengthCm) &&
        settings.MinimumHalfLengthCm > 0.0 &&
        settings.MaximumHalfLengthCm >= settings.MinimumHalfLengthCm &&
        Finite(settings.MinimumHalfWidthCm) &&
        Finite(settings.MaximumHalfWidthCm) &&
        settings.MinimumHalfWidthCm > 0.0 &&
        settings.MaximumHalfWidthCm >= settings.MinimumHalfWidthCm &&
        Finite(settings.NearMissLongitudinalClearanceCm) &&
        settings.NearMissLongitudinalClearanceCm >= 0.0 &&
        Finite(settings.NearMissLateralClearanceCm) &&
        settings.NearMissLateralClearanceCm >= 0.0 &&
        Finite(settings.FollowingGapWarningCm) &&
        settings.FollowingGapWarningCm > 0.0 &&
        Finite(settings.SideBySideLongitudinalCm) &&
        settings.SideBySideLongitudinalCm > 0.0 &&
        Finite(settings.SideBySideLateralCm) &&
        settings.SideBySideLateralCm > 0.0 &&
        Finite(settings.MinimumPassLateralSeparationCm) &&
        settings.MinimumPassLateralSeparationCm >= 0.0 &&
        Finite(settings.MinimumClosingSpeedCmS) &&
        settings.MinimumClosingSpeedCmS >= 0.0;
}

struct RaceIdentity final
{
    std::uint64_t Session = 0;
    std::uint64_t SessionRevision = 0;
    std::uint64_t Actor = 0;
    std::uint64_t Frame = 0;
    int Slot = -1;
    bool EngineObserved = false;
    bool BodySimulating = false;
    bool OriginalTrack = false;
};

inline bool ValidIdentity(const RaceIdentity& identity) noexcept
{
    return identity.Session != 0 &&
        identity.SessionRevision != 0 &&
        identity.Actor != 0 &&
        identity.Frame != 0 &&
        identity.Slot >= 0 && identity.Slot < FleetSize &&
        identity.EngineObserved &&
        identity.BodySimulating &&
        identity.OriginalTrack;
}

inline bool SameEpoch(const RaceIdentity& a, const RaceIdentity& b) noexcept
{
    return ValidIdentity(a) && ValidIdentity(b) &&
        a.Session == b.Session &&
        a.SessionRevision == b.SessionRevision;
}

struct CarSample final
{
    RaceIdentity Identity{};
    Vec2 PositionCm{};
    Vec2 VelocityCmS{};
    double HeadingRadians = 0.0;
    double TrackDistanceCm = 0.0;
    double TrackLateralOffsetCm = 0.0;
    double HalfLengthCm = 0.0;
    double HalfWidthCm = 0.0;
    double SensorConfidence = 0.0;
    double Throttle = 0.0;
    double Brake = 0.0;
    double Steering = 0.0;
    bool OriginalCollisionBody = false;
    bool OriginalPavement = false;
    bool LiveVelocityQualified = false;
};

inline bool ValidCarSample(const CarSample& car,
                           const TelemetrySettings& settings = {}) noexcept
{
    if (!ValidTelemetrySettings(settings) || !ValidIdentity(car.Identity))
    {
        return false;
    }
    const double speed = Length(car.VelocityCmS);
    return Finite(car.PositionCm) &&
        Finite(car.VelocityCmS) &&
        Finite(car.HeadingRadians) &&
        std::abs(car.HeadingRadians) <= Pi + 1.0e-6 &&
        Finite(car.TrackDistanceCm) &&
        car.TrackDistanceCm >= 0.0 &&
        Finite(car.TrackLateralOffsetCm) &&
        std::abs(car.TrackLateralOffsetCm) <= settings.MaximumRoadLateralOffsetCm &&
        Finite(car.HalfLengthCm) &&
        car.HalfLengthCm >= settings.MinimumHalfLengthCm &&
        car.HalfLengthCm <= settings.MaximumHalfLengthCm &&
        Finite(car.HalfWidthCm) &&
        car.HalfWidthCm >= settings.MinimumHalfWidthCm &&
        car.HalfWidthCm <= settings.MaximumHalfWidthCm &&
        Finite(car.SensorConfidence) &&
        car.SensorConfidence >= settings.MinimumConfidence &&
        car.SensorConfidence <= 1.0 &&
        Finite(car.Throttle) && car.Throttle >= 0.0 && car.Throttle <= 1.0 &&
        Finite(car.Brake) && car.Brake >= 0.0 && car.Brake <= 1.0 &&
        Finite(car.Steering) && car.Steering >= -1.0 && car.Steering <= 1.0 &&
        Finite(speed) && speed <= settings.MaximumVehicleSpeedCmS &&
        car.OriginalCollisionBody &&
        car.OriginalPavement &&
        car.LiveVelocityQualified;
}

struct Frame final
{
    std::array<CarSample, FleetSize> Cars{};
    double PhysicsClockSeconds = 0.0;
    double DeltaSeconds = 0.0;
    bool RaceGreen = false;
    bool OriginalCircuitConfirmed = false;
    bool SixCarRosterAuthenticated = false;
    bool OriginalTrackCollisionReady = false;
    bool EngineCommandIssuedByObserver = false;
    bool OfficialRaceResultModifiedByObserver = false;
};

inline std::array<std::uint64_t, FleetSize> ActorRoster(const Frame& frame) noexcept
{
    std::array<std::uint64_t, FleetSize> roster{};
    for (int slot = 0; slot < FleetSize; ++slot)
    {
        roster[static_cast<std::size_t>(slot)] =
            frame.Cars[static_cast<std::size_t>(slot)].Identity.Actor;
    }
    return roster;
}

inline bool ValidFrame(const Frame& frame,
                       const TelemetrySettings& settings = {}) noexcept
{
    if (!ValidTelemetrySettings(settings) ||
        !Finite(frame.PhysicsClockSeconds) ||
        frame.PhysicsClockSeconds < 0.0 ||
        !Finite(frame.DeltaSeconds) ||
        frame.DeltaSeconds <= 0.0 ||
        frame.DeltaSeconds > settings.MaximumFrameSeconds ||
        !frame.OriginalCircuitConfirmed ||
        !frame.SixCarRosterAuthenticated ||
        !frame.OriginalTrackCollisionReady ||
        frame.EngineCommandIssuedByObserver ||
        frame.OfficialRaceResultModifiedByObserver)
    {
        return false;
    }
    const auto& first = frame.Cars.front();
    if (!ValidCarSample(first, settings))
    {
        return false;
    }
    for (int slot = 0; slot < FleetSize; ++slot)
    {
        const auto& car = frame.Cars[static_cast<std::size_t>(slot)];
        if (!ValidCarSample(car, settings) ||
            car.Identity.Slot != slot ||
            !SameEpoch(first.Identity, car.Identity) ||
            first.Identity.Frame != car.Identity.Frame)
        {
            return false;
        }
        for (int other = slot + 1; other < FleetSize; ++other)
        {
            if (car.Identity.Actor ==
                frame.Cars[static_cast<std::size_t>(other)].Identity.Actor)
            {
                return false;
            }
        }
    }
    return true;
}

inline bool SameRoster(const Frame& a, const Frame& b) noexcept
{
    return ActorRoster(a) == ActorRoster(b);
}

inline bool SameFrameEpoch(const Frame& a, const Frame& b) noexcept
{
    return SameEpoch(a.Cars.front().Identity, b.Cars.front().Identity);
}

inline bool ContiguousFrame(const Frame& older,
                            const Frame& newer,
                            const TelemetrySettings& settings = {}) noexcept
{
    if (!ValidFrame(older, settings) ||
        !ValidFrame(newer, settings) ||
        !SameFrameEpoch(older, newer) ||
        !SameRoster(older, newer))
    {
        return false;
    }
    const std::uint64_t olderFrame = older.Cars.front().Identity.Frame;
    const std::uint64_t newerFrame = newer.Cars.front().Identity.Frame;
    if (newerFrame != olderFrame + 1)
    {
        return false;
    }
    const double interval = newer.PhysicsClockSeconds - older.PhysicsClockSeconds;
    if (!Finite(interval) ||
        interval <= 0.0 ||
        interval > settings.MaximumFrameSeconds + settings.MaximumClockSkewSeconds ||
        std::abs(interval - newer.DeltaSeconds) > settings.MaximumClockSkewSeconds)
    {
        return false;
    }
    for (int slot = 0; slot < FleetSize; ++slot)
    {
        const auto& before = older.Cars[static_cast<std::size_t>(slot)];
        const auto& after = newer.Cars[static_cast<std::size_t>(slot)];
        const double travel = Distance(before.PositionCm, after.PositionCm);
        const double beforeSpeed = Length(before.VelocityCmS);
        const double afterSpeed = Length(after.VelocityCmS);
        const double plausibleTravel =
            std::max(beforeSpeed, afterSpeed) * interval +
            settings.MaximumVehicleTravelAllowanceCm;
        if (!Finite(travel) || travel > plausibleTravel)
        {
            return false;
        }
        const double acceleration =
            Length(after.VelocityCmS - before.VelocityCmS) / interval;
        if (!Finite(acceleration) ||
            acceleration > settings.MaximumVehicleAccelerationCmS2)
        {
            return false;
        }
        const double headingRate =
            std::abs(AngleDelta(before.HeadingRadians, after.HeadingRadians)) /
            interval;
        if (!Finite(headingRate) ||
            headingRate > settings.MaximumHeadingRateRadiansPerSecond)
        {
            return false;
        }
    }
    return true;
}

struct PairMetrics final
{
    int FirstSlot = -1;
    int SecondSlot = -1;
    std::uint64_t FirstActor = 0;
    std::uint64_t SecondActor = 0;
    double ForwardSeparationCm = 0.0;
    double LateralSeparationCm = 0.0;
    double LongitudinalClearanceCm = 0.0;
    double LateralClearanceCm = 0.0;
    double RelativeForwardSpeedCmS = 0.0;
    double ClosingSpeedCmS = 0.0;
    double TimeToContactSeconds = std::numeric_limits<double>::infinity();
    double CenterDistanceCm = 0.0;
    bool Overlapping = false;
    bool NearMiss = false;
    bool FollowingGapWarning = false;
    bool SideBySide = false;
    bool PredictedContact = false;
    bool Valid = false;
};

inline PairMetrics ReviewPair(const CarSample& first,
                              const CarSample& second,
                              const TelemetrySettings& settings = {}) noexcept
{
    PairMetrics out;
    if (!ValidCarSample(first, settings) ||
        !ValidCarSample(second, settings) ||
        first.Identity.Actor == second.Identity.Actor ||
        first.Identity.Slot == second.Identity.Slot ||
        !SameEpoch(first.Identity, second.Identity) ||
        first.Identity.Frame != second.Identity.Frame)
    {
        return out;
    }
    const Vec2 heading = HeadingVector(first.HeadingRadians);
    const Vec2 displacement = second.PositionCm - first.PositionCm;
    const Vec2 relativeVelocity = second.VelocityCmS - first.VelocityCmS;
    out.FirstSlot = first.Identity.Slot;
    out.SecondSlot = second.Identity.Slot;
    out.FirstActor = first.Identity.Actor;
    out.SecondActor = second.Identity.Actor;
    out.ForwardSeparationCm = Dot(displacement, heading);
    out.LateralSeparationCm = Cross(heading, displacement);
    out.RelativeForwardSpeedCmS = Dot(relativeVelocity, heading);
    out.ClosingSpeedCmS = out.ForwardSeparationCm >= 0.0 ?
        std::max(0.0, -out.RelativeForwardSpeedCmS) :
        std::max(0.0, out.RelativeForwardSpeedCmS);
    out.LongitudinalClearanceCm = std::abs(out.ForwardSeparationCm) -
        first.HalfLengthCm - second.HalfLengthCm;
    out.LateralClearanceCm = std::abs(out.LateralSeparationCm) -
        first.HalfWidthCm - second.HalfWidthCm;
    out.CenterDistanceCm = Distance(first.PositionCm, second.PositionCm);
    out.Overlapping = out.LongitudinalClearanceCm <= 0.0 &&
        out.LateralClearanceCm <= 0.0;
    out.NearMiss = !out.Overlapping &&
        out.LongitudinalClearanceCm >= 0.0 &&
        out.LateralClearanceCm >= 0.0 &&
        out.LongitudinalClearanceCm <= settings.NearMissLongitudinalClearanceCm &&
        out.LateralClearanceCm <= settings.NearMissLateralClearanceCm;
    out.FollowingGapWarning = !out.Overlapping &&
        out.LongitudinalClearanceCm >= 0.0 &&
        out.LongitudinalClearanceCm < settings.FollowingGapWarningCm &&
        out.LateralClearanceCm <= 0.0 &&
        out.ClosingSpeedCmS >= settings.MinimumClosingSpeedCmS;
    out.SideBySide =
        std::abs(out.ForwardSeparationCm) <= settings.SideBySideLongitudinalCm &&
        std::abs(out.LateralSeparationCm) <= settings.SideBySideLateralCm &&
        std::abs(out.LateralSeparationCm) >= settings.MinimumPassLateralSeparationCm;
    if (!out.Overlapping && out.ClosingSpeedCmS > Epsilon &&
        out.LongitudinalClearanceCm > 0.0 &&
        out.LateralClearanceCm <= 0.0)
    {
        out.TimeToContactSeconds =
            out.LongitudinalClearanceCm / out.ClosingSpeedCmS;
        out.PredictedContact = out.TimeToContactSeconds <= settings.MaximumFrameSeconds;
    }
    out.Valid = Finite(out.ForwardSeparationCm) &&
        Finite(out.LateralSeparationCm) &&
        Finite(out.LongitudinalClearanceCm) &&
        Finite(out.LateralClearanceCm) &&
        Finite(out.RelativeForwardSpeedCmS) &&
        Finite(out.ClosingSpeedCmS) &&
        Finite(out.CenterDistanceCm);
    return out;
}

inline int PairIndex(int firstSlot, int secondSlot) noexcept
{
    if (firstSlot < 0 || secondSlot < 0 ||
        firstSlot >= FleetSize || secondSlot >= FleetSize ||
        firstSlot == secondSlot)
    {
        return -1;
    }
    if (firstSlot > secondSlot)
    {
        std::swap(firstSlot, secondSlot);
    }
    int index = 0;
    for (int first = 0; first < FleetSize; ++first)
    {
        for (int second = first + 1; second < FleetSize; ++second)
        {
            if (first == firstSlot && second == secondSlot)
            {
                return index;
            }
            ++index;
        }
    }
    return -1;
}

struct ReviewedFrame final
{
    Frame Source{};
    std::array<PairMetrics, PairCount> Pairs{};
    std::array<double, FleetSize> SpeedsCmS{};
    double MinimumConfidence = 1.0;
    double MaximumSpeedCmS = 0.0;
    double MeanSpeedCmS = 0.0;
    double FleetSpreadCm = 0.0;
    double NearestCenterDistanceCm = std::numeric_limits<double>::infinity();
    double MinimumLongitudinalClearanceCm = std::numeric_limits<double>::infinity();
    double MinimumLateralClearanceCm = std::numeric_limits<double>::infinity();
    double MinimumTimeToContactSeconds = std::numeric_limits<double>::infinity();
    int OverlappingPairs = 0;
    int NearMissPairs = 0;
    int FollowingGapWarnings = 0;
    int SideBySidePairs = 0;
    int PredictedContactPairs = 0;
    bool Valid = false;
};

inline ReviewedFrame ReviewFrame(const Frame& frame,
                                 const TelemetrySettings& settings = {}) noexcept
{
    ReviewedFrame out;
    if (!ValidFrame(frame, settings))
    {
        return out;
    }
    out.Source = frame;
    double minimumTrack = std::numeric_limits<double>::infinity();
    double maximumTrack = -std::numeric_limits<double>::infinity();
    double speedTotal = 0.0;
    for (int slot = 0; slot < FleetSize; ++slot)
    {
        const auto& car = frame.Cars[static_cast<std::size_t>(slot)];
        const double speed = Length(car.VelocityCmS);
        out.SpeedsCmS[static_cast<std::size_t>(slot)] = speed;
        out.MinimumConfidence = std::min(out.MinimumConfidence, car.SensorConfidence);
        out.MaximumSpeedCmS = std::max(out.MaximumSpeedCmS, speed);
        speedTotal += speed;
        minimumTrack = std::min(minimumTrack, car.TrackDistanceCm);
        maximumTrack = std::max(maximumTrack, car.TrackDistanceCm);
    }
    out.MeanSpeedCmS = speedTotal / static_cast<double>(FleetSize);
    out.FleetSpreadCm = maximumTrack - minimumTrack;
    int index = 0;
    for (int first = 0; first < FleetSize; ++first)
    {
        for (int second = first + 1; second < FleetSize; ++second)
        {
            const auto pair = ReviewPair(
                frame.Cars[static_cast<std::size_t>(first)],
                frame.Cars[static_cast<std::size_t>(second)],
                settings);
            if (!pair.Valid)
            {
                return {};
            }
            out.Pairs[static_cast<std::size_t>(index++)] = pair;
            out.NearestCenterDistanceCm =
                std::min(out.NearestCenterDistanceCm, pair.CenterDistanceCm);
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
            out.OverlappingPairs += pair.Overlapping ? 1 : 0;
            out.NearMissPairs += pair.NearMiss ? 1 : 0;
            out.FollowingGapWarnings += pair.FollowingGapWarning ? 1 : 0;
            out.SideBySidePairs += pair.SideBySide ? 1 : 0;
            out.PredictedContactPairs += pair.PredictedContact ? 1 : 0;
        }
    }
    out.Valid = index == PairCount &&
        Finite(out.MinimumConfidence) &&
        Finite(out.MaximumSpeedCmS) &&
        Finite(out.MeanSpeedCmS) &&
        Finite(out.FleetSpreadCm) &&
        Finite(out.NearestCenterDistanceCm) &&
        Finite(out.MinimumLongitudinalClearanceCm) &&
        Finite(out.MinimumLateralClearanceCm) &&
        !frame.EngineCommandIssuedByObserver &&
        !frame.OfficialRaceResultModifiedByObserver;
    return out;
}

struct FrameDelta final
{
    std::array<double, FleetSize> AccelerationCmS2{};
    std::array<double, FleetSize> LongitudinalAccelerationCmS2{};
    std::array<double, FleetSize> LateralAccelerationCmS2{};
    std::array<double, FleetSize> HeadingRateRadiansPerSecond{};
    std::array<double, FleetSize> TravelCm{};
    std::array<double, FleetSize> TrackProgressCm{};
    double IntervalSeconds = 0.0;
    double FleetMeanAccelerationCmS2 = 0.0;
    double FleetMaximumAccelerationCmS2 = 0.0;
    bool Valid = false;
};

inline FrameDelta ReviewFrameDelta(const Frame& older,
                                   const Frame& newer,
                                   const TelemetrySettings& settings = {}) noexcept
{
    FrameDelta out;
    if (!ContiguousFrame(older, newer, settings))
    {
        return out;
    }
    out.IntervalSeconds = newer.PhysicsClockSeconds - older.PhysicsClockSeconds;
    double totalAcceleration = 0.0;
    for (int slot = 0; slot < FleetSize; ++slot)
    {
        const auto index = static_cast<std::size_t>(slot);
        const auto& before = older.Cars[index];
        const auto& after = newer.Cars[index];
        const Vec2 acceleration =
            (after.VelocityCmS - before.VelocityCmS) / out.IntervalSeconds;
        const Vec2 heading = HeadingVector(before.HeadingRadians);
        const double magnitude = Length(acceleration);
        out.AccelerationCmS2[index] = magnitude;
        out.LongitudinalAccelerationCmS2[index] = Dot(acceleration, heading);
        out.LateralAccelerationCmS2[index] = Cross(heading, acceleration);
        out.HeadingRateRadiansPerSecond[index] =
            AngleDelta(before.HeadingRadians, after.HeadingRadians) /
            out.IntervalSeconds;
        out.TravelCm[index] = Distance(before.PositionCm, after.PositionCm);
        out.TrackProgressCm[index] = after.TrackDistanceCm - before.TrackDistanceCm;
        totalAcceleration += magnitude;
        out.FleetMaximumAccelerationCmS2 =
            std::max(out.FleetMaximumAccelerationCmS2, magnitude);
    }
    out.FleetMeanAccelerationCmS2 = totalAcceleration / static_cast<double>(FleetSize);
    out.Valid = Finite(out.IntervalSeconds) && out.IntervalSeconds > 0.0 &&
        Finite(out.FleetMeanAccelerationCmS2) &&
        Finite(out.FleetMaximumAccelerationCmS2);
    return out;
}

struct InterpolatedFrame final
{
    Frame Source{};
    double Alpha = 0.0;
    std::uint64_t EarlierFrame = 0;
    std::uint64_t LaterFrame = 0;
    bool Interpolated = false;
    bool Valid = false;
};

inline InterpolatedFrame InterpolateFrame(const Frame& older,
                                          const Frame& newer,
                                          double requestedClockSeconds,
                                          const TelemetrySettings& settings = {}) noexcept
{
    InterpolatedFrame out;
    if (!ContiguousFrame(older, newer, settings) ||
        !Finite(requestedClockSeconds) ||
        requestedClockSeconds < older.PhysicsClockSeconds ||
        requestedClockSeconds > newer.PhysicsClockSeconds)
    {
        return out;
    }
    const double interval = newer.PhysicsClockSeconds - older.PhysicsClockSeconds;
    const double alpha = interval > Epsilon ?
        (requestedClockSeconds - older.PhysicsClockSeconds) / interval : 0.0;
    out.Source = older;
    out.Source.PhysicsClockSeconds = requestedClockSeconds;
    out.Source.DeltaSeconds = Lerp(older.DeltaSeconds, newer.DeltaSeconds, alpha);
    for (int slot = 0; slot < FleetSize; ++slot)
    {
        const auto index = static_cast<std::size_t>(slot);
        const auto& before = older.Cars[index];
        const auto& after = newer.Cars[index];
        auto& target = out.Source.Cars[index];
        target.PositionCm = Lerp(before.PositionCm, after.PositionCm, alpha);
        target.VelocityCmS = Lerp(before.VelocityCmS, after.VelocityCmS, alpha);
        target.HeadingRadians = LerpAngle(before.HeadingRadians, after.HeadingRadians, alpha);
        target.TrackDistanceCm = Lerp(before.TrackDistanceCm, after.TrackDistanceCm, alpha);
        target.TrackLateralOffsetCm =
            Lerp(before.TrackLateralOffsetCm, after.TrackLateralOffsetCm, alpha);
        target.SensorConfidence =
            std::min(before.SensorConfidence, after.SensorConfidence);
        target.Throttle = Lerp(before.Throttle, after.Throttle, alpha);
        target.Brake = Lerp(before.Brake, after.Brake, alpha);
        target.Steering = Lerp(before.Steering, after.Steering, alpha);
    }
    out.Alpha = Clamp(alpha, 0.0, 1.0);
    out.EarlierFrame = older.Cars.front().Identity.Frame;
    out.LaterFrame = newer.Cars.front().Identity.Frame;
    out.Interpolated = out.Alpha > Epsilon && out.Alpha < 1.0 - Epsilon;
    out.Valid = ValidFrame(out.Source, settings);
    return out;
}

struct RunningStats final
{
    std::uint64_t Count = 0;
    double Minimum = std::numeric_limits<double>::infinity();
    double Maximum = -std::numeric_limits<double>::infinity();
    double Mean = 0.0;
    double M2 = 0.0;

    bool Observe(double value) noexcept
    {
        if (!Finite(value))
        {
            return false;
        }
        ++Count;
        Minimum = std::min(Minimum, value);
        Maximum = std::max(Maximum, value);
        const double delta = value - Mean;
        Mean += delta / static_cast<double>(Count);
        const double secondDelta = value - Mean;
        M2 += delta * secondDelta;
        return true;
    }

    [[nodiscard]] double Variance() const noexcept
    {
        return Count > 1 ? M2 / static_cast<double>(Count - 1) : 0.0;
    }

    [[nodiscard]] double StandardDeviation() const noexcept
    {
        return std::sqrt(std::max(0.0, Variance()));
    }

    [[nodiscard]] bool Valid() const noexcept
    {
        return Count > 0 && Finite(Minimum) && Finite(Maximum) &&
            Finite(Mean) && Finite(M2) && Minimum <= Maximum;
    }
};

struct WeightedStats final
{
    double TotalWeight = 0.0;
    double WeightedSum = 0.0;
    double WeightedSquareSum = 0.0;
    double Minimum = std::numeric_limits<double>::infinity();
    double Maximum = -std::numeric_limits<double>::infinity();
    std::uint64_t Count = 0;

    bool Observe(double value, double weight) noexcept
    {
        if (!Finite(value) || !Finite(weight) || weight <= 0.0)
        {
            return false;
        }
        ++Count;
        TotalWeight += weight;
        WeightedSum += value * weight;
        WeightedSquareSum += value * value * weight;
        Minimum = std::min(Minimum, value);
        Maximum = std::max(Maximum, value);
        return Finite(TotalWeight) && Finite(WeightedSum) &&
            Finite(WeightedSquareSum);
    }

    [[nodiscard]] double Mean() const noexcept
    {
        return TotalWeight > Epsilon ? WeightedSum / TotalWeight : 0.0;
    }

    [[nodiscard]] double Variance() const noexcept
    {
        if (TotalWeight <= Epsilon)
        {
            return 0.0;
        }
        const double mean = Mean();
        return std::max(0.0, WeightedSquareSum / TotalWeight - mean * mean);
    }

    [[nodiscard]] double StandardDeviation() const noexcept
    {
        return std::sqrt(Variance());
    }

    [[nodiscard]] bool Valid() const noexcept
    {
        return Count > 0 && TotalWeight > Epsilon &&
            Finite(TotalWeight) && Finite(WeightedSum) &&
            Finite(WeightedSquareSum) && Finite(Minimum) &&
            Finite(Maximum) && Minimum <= Maximum;
    }
};

inline std::optional<int> SlotForActor(const Frame& frame,
                                       std::uint64_t actor) noexcept
{
    if (actor == 0)
    {
        return std::nullopt;
    }
    for (int slot = 0; slot < FleetSize; ++slot)
    {
        if (frame.Cars[static_cast<std::size_t>(slot)].Identity.Actor == actor)
        {
            return slot;
        }
    }
    return std::nullopt;
}

inline std::optional<PairMetrics> PairForSlots(const ReviewedFrame& frame,
                                               int firstSlot,
                                               int secondSlot) noexcept
{
    const int index = PairIndex(firstSlot, secondSlot);
    if (!frame.Valid || index < 0)
    {
        return std::nullopt;
    }
    const auto& pair = frame.Pairs[static_cast<std::size_t>(index)];
    return pair.Valid ? std::optional<PairMetrics>{pair} : std::nullopt;
}

} // namespace latebrake::racecraft::telemetry
