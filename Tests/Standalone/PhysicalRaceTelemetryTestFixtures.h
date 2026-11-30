#pragma once

#include "Racecraft/PhysicalRaceSessionReview.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string_view>

namespace latebrake::racecraft::telemetry::test
{
inline void Require(bool condition, std::string_view message)
{
    if (!condition)
    {
        std::cerr << "PhysicalRaceTelemetry FAIL: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

inline CarSample MakeCar(int slot,
                         double x,
                         double y,
                         double speedCmS,
                         std::uint64_t frame = 100,
                         double clockSeconds = 10.0)
{
    CarSample car;
    car.Identity.Session = 7001;
    car.Identity.SessionRevision = 9;
    car.Identity.Actor = 90000u + static_cast<std::uint64_t>(slot);
    car.Identity.Frame = frame;
    car.Identity.Slot = slot;
    car.Identity.EngineObserved = true;
    car.Identity.BodySimulating = true;
    car.Identity.OriginalTrack = true;
    car.PositionCm = {x, y};
    car.VelocityCmS = {speedCmS, 0.0};
    car.HeadingRadians = 0.0;
    car.TrackDistanceCm = 50000.0 + x;
    car.TrackLateralOffsetCm = y;
    car.HalfLengthCm = 220.0;
    car.HalfWidthCm = 95.0;
    car.SensorConfidence = 1.0;
    car.Throttle = 0.62;
    car.Brake = 0.0;
    car.Steering = 0.0;
    car.OriginalCollisionBody = true;
    car.OriginalPavement = true;
    car.LiveVelocityQualified = true;
    (void)clockSeconds;
    return car;
}

inline Frame MakeFrame(std::uint64_t frameNumber = 100,
                       double clockSeconds = 10.0,
                       double deltaSeconds = 0.1)
{
    Frame frame;
    frame.PhysicsClockSeconds = clockSeconds;
    frame.DeltaSeconds = deltaSeconds;
    frame.RaceGreen = true;
    frame.OriginalCircuitConfirmed = true;
    frame.SixCarRosterAuthenticated = true;
    frame.OriginalTrackCollisionReady = true;
    const std::array<double, FleetSize> x{
        0.0, 1800.0, -1900.0, -3900.0, -5900.0, -7900.0};
    const std::array<double, FleetSize> y{
        0.0, 0.0, 0.0, 120.0, -120.0, 0.0};
    const std::array<double, FleetSize> speed{
        3300.0, 3000.0, 3200.0, 3100.0, 3000.0, 2950.0};
    for (int slot = 0; slot < FleetSize; ++slot)
    {
        frame.Cars[static_cast<std::size_t>(slot)] = MakeCar(
            slot,
            x[static_cast<std::size_t>(slot)],
            y[static_cast<std::size_t>(slot)],
            speed[static_cast<std::size_t>(slot)],
            frameNumber,
            clockSeconds);
    }
    return frame;
}

inline void Advance(Frame& frame, double deltaSeconds = 0.1)
{
    frame.DeltaSeconds = deltaSeconds;
    frame.PhysicsClockSeconds += deltaSeconds;
    for (auto& car : frame.Cars)
    {
        car.PositionCm = car.PositionCm + car.VelocityCmS * deltaSeconds;
        car.TrackDistanceCm += Length(car.VelocityCmS) * deltaSeconds;
        ++car.Identity.Frame;
    }
}

inline void AdvanceWithAcceleration(Frame& frame,
                                    int slot,
                                    double accelerationCmS2,
                                    double deltaSeconds = 0.1)
{
    Require(slot >= 0 && slot < FleetSize, "fixture acceleration slot valid");
    frame.DeltaSeconds = deltaSeconds;
    frame.PhysicsClockSeconds += deltaSeconds;
    for (int current = 0; current < FleetSize; ++current)
    {
        auto& car = frame.Cars[static_cast<std::size_t>(current)];
        if (current == slot)
        {
            car.VelocityCmS.X += accelerationCmS2 * deltaSeconds;
        }
        car.PositionCm = car.PositionCm + car.VelocityCmS * deltaSeconds;
        car.TrackDistanceCm += Length(car.VelocityCmS) * deltaSeconds;
        ++car.Identity.Frame;
    }
}

inline void AdvanceWithHeading(Frame& frame,
                               int slot,
                               double headingRateRadS,
                               double deltaSeconds = 0.1)
{
    Require(slot >= 0 && slot < FleetSize, "fixture heading slot valid");
    frame.DeltaSeconds = deltaSeconds;
    frame.PhysicsClockSeconds += deltaSeconds;
    for (int current = 0; current < FleetSize; ++current)
    {
        auto& car = frame.Cars[static_cast<std::size_t>(current)];
        if (current == slot)
        {
            car.HeadingRadians = NormalizeAngle(
                car.HeadingRadians + headingRateRadS * deltaSeconds);
            const double speed = Length(car.VelocityCmS);
            car.VelocityCmS = HeadingVector(car.HeadingRadians) * speed;
        }
        car.PositionCm = car.PositionCm + car.VelocityCmS * deltaSeconds;
        car.TrackDistanceCm += Length(car.VelocityCmS) * deltaSeconds;
        ++car.Identity.Frame;
    }
}

inline void SetCarPose(Frame& frame,
                       int slot,
                       double x,
                       double y,
                       double speedCmS)
{
    Require(slot >= 0 && slot < FleetSize, "fixture pose slot valid");
    auto& car = frame.Cars[static_cast<std::size_t>(slot)];
    car.PositionCm = {x, y};
    car.TrackDistanceCm = 50000.0 + x;
    car.TrackLateralOffsetCm = y;
    car.VelocityCmS = {speedCmS, 0.0};
}

inline void SetPair(Frame& frame,
                    int firstSlot,
                    int secondSlot,
                    double firstX,
                    double firstY,
                    double secondX,
                    double secondY,
                    double firstSpeed,
                    double secondSpeed)
{
    SetCarPose(frame, firstSlot, firstX, firstY, firstSpeed);
    SetCarPose(frame, secondSlot, secondX, secondY, secondSpeed);
}

inline void KeepOtherCarsFar(Frame& frame,
                             int firstSlot,
                             int secondSlot)
{
    double x = -12000.0;
    for (int slot = 0; slot < FleetSize; ++slot)
    {
        if (slot == firstSlot || slot == secondSlot)
        {
            continue;
        }
        SetCarPose(frame, slot, x, 900.0, 2500.0);
        x -= 3000.0;
    }
}

inline Frame MakeContactFrame(std::uint64_t frameNumber = 100,
                              double clockSeconds = 10.0)
{
    auto frame = MakeFrame(frameNumber, clockSeconds);
    KeepOtherCarsFar(frame, 0, 1);
    SetPair(frame, 0, 1, 0.0, 0.0, 300.0, 0.0, 3200.0, 3000.0);
    return frame;
}

inline Frame MakeNearMissFrame(std::uint64_t frameNumber = 100,
                               double clockSeconds = 10.0)
{
    auto frame = MakeFrame(frameNumber, clockSeconds);
    KeepOtherCarsFar(frame, 0, 1);
    SetPair(frame, 0, 1, 0.0, 0.0, 520.0, 260.0, 3300.0, 2800.0);
    return frame;
}

inline Frame MakeFollowingRiskFrame(std::uint64_t frameNumber = 100,
                                    double clockSeconds = 10.0)
{
    auto frame = MakeFrame(frameNumber, clockSeconds);
    KeepOtherCarsFar(frame, 0, 1);
    SetPair(frame, 0, 1, 0.0, 0.0, 780.0, 0.0, 3800.0, 2600.0);
    return frame;
}

inline Frame MakeSideBySideFrame(std::uint64_t frameNumber = 100,
                                 double clockSeconds = 10.0)
{
    auto frame = MakeFrame(frameNumber, clockSeconds);
    KeepOtherCarsFar(frame, 0, 1);
    SetPair(frame, 0, 1, 0.0, -180.0, 60.0, 180.0, 3300.0, 3250.0);
    return frame;
}

inline Frame MakeSeparatedFrame(std::uint64_t frameNumber = 100,
                                double clockSeconds = 10.0)
{
    auto frame = MakeFrame(frameNumber, clockSeconds);
    KeepOtherCarsFar(frame, 0, 1);
    SetPair(frame, 0, 1, 0.0, 0.0, 2600.0, 0.0, 3200.0, 3000.0);
    return frame;
}

inline Frame MakePackFrame(std::uint64_t frameNumber = 100,
                           double clockSeconds = 10.0)
{
    auto frame = MakeFrame(frameNumber, clockSeconds);
    const std::array<double, FleetSize> x{0.0, -700.0, -1450.0, -7000.0, -7750.0, -15000.0};
    for (int slot = 0; slot < FleetSize; ++slot)
    {
        SetCarPose(frame,
                   slot,
                   x[static_cast<std::size_t>(slot)],
                   slot % 2 == 0 ? -80.0 : 80.0,
                   3000.0 + 50.0 * slot);
    }
    return frame;
}

inline void NormalizeTrackDistance(Frame& frame)
{
    for (auto& car : frame.Cars)
    {
        car.TrackDistanceCm = std::max(0.0, 50000.0 + car.PositionCm.X);
        car.TrackLateralOffsetCm = car.PositionCm.Y;
    }
}

inline void ChangeRoster(Frame& frame, int slot, std::uint64_t delta = 1000)
{
    Require(slot >= 0 && slot < FleetSize, "fixture roster slot valid");
    frame.Cars[static_cast<std::size_t>(slot)].Identity.Actor += delta;
}

inline void ChangeSession(Frame& frame, std::uint64_t delta = 1)
{
    for (auto& car : frame.Cars)
    {
        car.Identity.Session += delta;
        car.Identity.SessionRevision += delta;
    }
}

inline void SetConfidence(Frame& frame, double confidence)
{
    for (auto& car : frame.Cars)
    {
        car.SensorConfidence = confidence;
    }
}

inline void SetSteeringWave(Frame& frame, int tick)
{
    const double value = tick % 2 == 0 ? 0.65 : -0.65;
    for (auto& car : frame.Cars)
    {
        car.Steering = value;
    }
}

inline void SetSmoothControls(Frame& frame, double phase)
{
    const double throttle = 0.55 + 0.05 * std::sin(phase);
    const double steering = 0.08 * std::sin(phase * 0.5);
    for (auto& car : frame.Cars)
    {
        car.Throttle = Clamp(throttle, 0.0, 1.0);
        car.Brake = 0.0;
        car.Steering = Clamp(steering, -1.0, 1.0);
    }
}

inline PhysicalRaceTelemetryHistory BuildStableHistory(int frames = 40,
                                                       double deltaSeconds = 0.1)
{
    Require(frames >= 2, "stable history requires at least two frames");
    PhysicalRaceTelemetryHistory history;
    Require(history.Configure({}), "stable history configures");
    auto frame = MakeFrame(100, 10.0, deltaSeconds);
    Require(history.Append(frame) == HistoryFault::None,
            "stable history first frame accepted");
    for (int index = 1; index < frames; ++index)
    {
        SetSmoothControls(frame, static_cast<double>(index) * 0.1);
        Advance(frame, deltaSeconds);
        Require(history.Append(frame) == HistoryFault::None,
                "stable history continuous frame accepted");
    }
    return history;
}

inline void RequireReadOnly(const Frame& frame)
{
    Require(!frame.EngineCommandIssuedByObserver,
            "observer does not issue engine command");
    Require(!frame.OfficialRaceResultModifiedByObserver,
            "observer does not modify official race result");
}

inline void RequireReviewReadOnly(const SessionReview& review)
{
    Require(review.ObserverReadOnly,
            "session review remains observer only");
    Require(review.OfficialClassificationUntouched,
            "session review does not alter official classification");
    Require(review.VehicleControlUntouched,
            "session review does not alter vehicle controls");
    for (const auto& coach : review.Coach)
    {
        Require(coach.ReadOnlyAdvice,
                "coach never issues vehicle control commands");
    }
}

} // namespace latebrake::racecraft::telemetry::test
