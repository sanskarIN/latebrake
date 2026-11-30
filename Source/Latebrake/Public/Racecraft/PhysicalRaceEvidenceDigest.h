#pragma once

#include "Racecraft/PhysicalRaceTelemetryHistory.h"
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::racecraft::telemetry
{
inline constexpr std::uint64_t FnvOffsetBasis = 14695981039346656037ull;
inline constexpr std::uint64_t FnvPrime = 1099511628211ull;

class EvidenceHasher final
{
public:
    void Reset() noexcept
    {
        Value = FnvOffsetBasis;
        Bytes = 0;
    }

    void AddByte(std::uint8_t value) noexcept
    {
        Value ^= static_cast<std::uint64_t>(value);
        Value *= FnvPrime;
        ++Bytes;
    }

    void AddBool(bool value) noexcept
    {
        AddByte(value ? 1u : 0u);
    }

    void AddU16(std::uint16_t value) noexcept
    {
        for (int shift = 0; shift < 16; shift += 8)
        {
            AddByte(static_cast<std::uint8_t>((value >> shift) & 0xffu));
        }
    }

    void AddU32(std::uint32_t value) noexcept
    {
        for (int shift = 0; shift < 32; shift += 8)
        {
            AddByte(static_cast<std::uint8_t>((value >> shift) & 0xffu));
        }
    }

    void AddU64(std::uint64_t value) noexcept
    {
        for (int shift = 0; shift < 64; shift += 8)
        {
            AddByte(static_cast<std::uint8_t>((value >> shift) & 0xffu));
        }
    }

    void AddI32(std::int32_t value) noexcept
    {
        AddU32(std::bit_cast<std::uint32_t>(value));
    }

    void AddDouble(double value) noexcept
    {
        AddU64(std::bit_cast<std::uint64_t>(value));
    }

    void AddVec2(Vec2 value) noexcept
    {
        AddDouble(value.X);
        AddDouble(value.Y);
    }

    [[nodiscard]] std::uint64_t Digest() const noexcept
    {
        return Value;
    }

    [[nodiscard]] std::uint64_t ByteCount() const noexcept
    {
        return Bytes;
    }

private:
    std::uint64_t Value = FnvOffsetBasis;
    std::uint64_t Bytes = 0;
};

inline void HashIdentity(EvidenceHasher& hash, const RaceIdentity& identity) noexcept
{
    hash.AddU64(identity.Session);
    hash.AddU64(identity.SessionRevision);
    hash.AddU64(identity.Actor);
    hash.AddU64(identity.Frame);
    hash.AddI32(identity.Slot);
    hash.AddBool(identity.EngineObserved);
    hash.AddBool(identity.BodySimulating);
    hash.AddBool(identity.OriginalTrack);
}

inline void HashCar(EvidenceHasher& hash, const CarSample& car) noexcept
{
    HashIdentity(hash, car.Identity);
    hash.AddVec2(car.PositionCm);
    hash.AddVec2(car.VelocityCmS);
    hash.AddDouble(car.HeadingRadians);
    hash.AddDouble(car.TrackDistanceCm);
    hash.AddDouble(car.TrackLateralOffsetCm);
    hash.AddDouble(car.HalfLengthCm);
    hash.AddDouble(car.HalfWidthCm);
    hash.AddDouble(car.SensorConfidence);
    hash.AddDouble(car.Throttle);
    hash.AddDouble(car.Brake);
    hash.AddDouble(car.Steering);
    hash.AddBool(car.OriginalCollisionBody);
    hash.AddBool(car.OriginalPavement);
    hash.AddBool(car.LiveVelocityQualified);
}

inline std::uint64_t DigestFrame(const Frame& frame,
                                 const TelemetrySettings& settings = {}) noexcept
{
    if (!ValidFrame(frame, settings))
    {
        return 0;
    }
    EvidenceHasher hash;
    hash.AddU32(0x4c425446u);
    hash.AddU16(1u);
    hash.AddU16(static_cast<std::uint16_t>(FleetSize));
    hash.AddDouble(frame.PhysicsClockSeconds);
    hash.AddDouble(frame.DeltaSeconds);
    hash.AddBool(frame.RaceGreen);
    hash.AddBool(frame.OriginalCircuitConfirmed);
    hash.AddBool(frame.SixCarRosterAuthenticated);
    hash.AddBool(frame.OriginalTrackCollisionReady);
    hash.AddBool(frame.EngineCommandIssuedByObserver);
    hash.AddBool(frame.OfficialRaceResultModifiedByObserver);
    for (const auto& car : frame.Cars)
    {
        HashCar(hash, car);
    }
    return hash.Digest();
}

struct FrameReceipt final
{
    std::uint64_t Frame = 0;
    double ClockSeconds = 0.0;
    std::uint64_t Digest = 0;
    std::uint64_t PreviousDigest = 0;
    std::uint64_t ChainDigest = 0;
    std::uint64_t Session = 0;
    std::uint64_t SessionRevision = 0;
    std::array<std::uint64_t, FleetSize> Roster{};
    bool ObserverReadOnly = true;
    bool Valid = false;
};

inline FrameReceipt BuildFrameReceipt(const Frame& frame,
                                      std::uint64_t previousChainDigest,
                                      const TelemetrySettings& settings = {}) noexcept
{
    FrameReceipt out;
    const std::uint64_t digest = DigestFrame(frame, settings);
    if (digest == 0)
    {
        return out;
    }
    EvidenceHasher chain;
    chain.AddU32(0x4c424348u);
    chain.AddU16(1u);
    chain.AddU64(previousChainDigest);
    chain.AddU64(digest);
    chain.AddU64(frame.Cars.front().Identity.Frame);
    chain.AddDouble(frame.PhysicsClockSeconds);
    out.Frame = frame.Cars.front().Identity.Frame;
    out.ClockSeconds = frame.PhysicsClockSeconds;
    out.Digest = digest;
    out.PreviousDigest = previousChainDigest;
    out.ChainDigest = chain.Digest();
    out.Session = frame.Cars.front().Identity.Session;
    out.SessionRevision = frame.Cars.front().Identity.SessionRevision;
    out.Roster = ActorRoster(frame);
    out.ObserverReadOnly = !frame.EngineCommandIssuedByObserver &&
        !frame.OfficialRaceResultModifiedByObserver;
    out.Valid = out.Frame != 0 && out.Digest != 0 && out.ChainDigest != 0 &&
        out.Session != 0 && out.SessionRevision != 0 && out.ObserverReadOnly;
    return out;
}

struct EvidenceManifest final
{
    std::uint64_t Session = 0;
    std::uint64_t SessionRevision = 0;
    std::array<std::uint64_t, FleetSize> Roster{};
    std::uint64_t FirstFrame = 0;
    std::uint64_t LastFrame = 0;
    double FirstClockSeconds = 0.0;
    double LastClockSeconds = 0.0;
    double DurationSeconds = 0.0;
    std::size_t FrameCount = 0;
    std::uint64_t FirstFrameDigest = 0;
    std::uint64_t LastFrameDigest = 0;
    std::uint64_t ChainDigest = 0;
    std::uint64_t ContentDigest = 0;
    bool ContinuousFrames = false;
    bool StableRoster = false;
    bool ObserverReadOnly = true;
    bool Valid = false;
};

inline EvidenceManifest BuildEvidenceManifest(
    const PhysicalRaceTelemetryHistory& history,
    HistoryWindow window) noexcept
{
    EvidenceManifest out;
    if (!window.Valid || window.EndOldestIndex >= history.Size())
    {
        return out;
    }
    EvidenceHasher content;
    content.AddU32(0x4c424d46u);
    content.AddU16(1u);
    std::uint64_t chainDigest = 0;
    std::array<std::uint64_t, FleetSize> roster{};
    bool hasRoster = false;
    const Frame* previous = nullptr;
    for (std::size_t index = window.BeginOldestIndex;
         index <= window.EndOldestIndex; ++index)
    {
        const auto* reviewed = history.OldestFirst(index);
        if (!reviewed || !reviewed->Valid)
        {
            return {};
        }
        const auto receipt = BuildFrameReceipt(
            reviewed->Source, chainDigest, history.GetSettings());
        if (!receipt.Valid)
        {
            return {};
        }
        if (!hasRoster)
        {
            roster = receipt.Roster;
            out.Session = receipt.Session;
            out.SessionRevision = receipt.SessionRevision;
            out.FirstFrame = receipt.Frame;
            out.FirstClockSeconds = receipt.ClockSeconds;
            out.FirstFrameDigest = receipt.Digest;
            hasRoster = true;
        }
        else if (receipt.Roster != roster || receipt.Session != out.Session ||
                 receipt.SessionRevision != out.SessionRevision)
        {
            return {};
        }
        if (previous && !ContiguousFrame(*previous, reviewed->Source,
                                         history.GetSettings()))
        {
            return {};
        }
        chainDigest = receipt.ChainDigest;
        content.AddU64(receipt.Digest);
        content.AddU64(receipt.ChainDigest);
        content.AddU64(receipt.Frame);
        out.LastFrame = receipt.Frame;
        out.LastClockSeconds = receipt.ClockSeconds;
        out.LastFrameDigest = receipt.Digest;
        out.ObserverReadOnly = out.ObserverReadOnly && receipt.ObserverReadOnly;
        ++out.FrameCount;
        previous = &reviewed->Source;
    }
    out.Roster = roster;
    out.DurationSeconds = std::max(0.0, out.LastClockSeconds - out.FirstClockSeconds);
    out.ChainDigest = chainDigest;
    out.ContentDigest = content.Digest();
    out.ContinuousFrames = out.FrameCount == 1 ||
        out.LastFrame == out.FirstFrame + out.FrameCount - 1;
    out.StableRoster = hasRoster;
    out.Valid = out.FrameCount == window.FrameCount && out.FrameCount > 0 &&
        out.Session != 0 && out.SessionRevision != 0 &&
        out.FirstFrame != 0 && out.LastFrame >= out.FirstFrame &&
        out.FirstFrameDigest != 0 && out.LastFrameDigest != 0 &&
        out.ChainDigest != 0 && out.ContentDigest != 0 &&
        out.ContinuousFrames && out.StableRoster && out.ObserverReadOnly &&
        Finite(out.FirstClockSeconds) && Finite(out.LastClockSeconds) &&
        Finite(out.DurationSeconds);
    return out;
}

inline bool EvidenceManifestsEqual(const EvidenceManifest& a,
                                   const EvidenceManifest& b) noexcept
{
    return a.Valid && b.Valid &&
        a.Session == b.Session &&
        a.SessionRevision == b.SessionRevision &&
        a.Roster == b.Roster &&
        a.FirstFrame == b.FirstFrame && a.LastFrame == b.LastFrame &&
        a.FrameCount == b.FrameCount &&
        a.FirstFrameDigest == b.FirstFrameDigest &&
        a.LastFrameDigest == b.LastFrameDigest &&
        a.ChainDigest == b.ChainDigest &&
        a.ContentDigest == b.ContentDigest &&
        a.ContinuousFrames == b.ContinuousFrames &&
        a.StableRoster == b.StableRoster &&
        a.ObserverReadOnly == b.ObserverReadOnly;
}

struct EvidenceChunk final
{
    std::uint64_t FirstFrame = 0;
    std::uint64_t LastFrame = 0;
    std::size_t FrameCount = 0;
    std::uint64_t Digest = 0;
    bool Valid = false;
};

inline EvidenceChunk DigestEvidenceChunk(
    const PhysicalRaceTelemetryHistory& history,
    HistoryWindow window) noexcept
{
    EvidenceChunk out;
    if (!window.Valid || window.EndOldestIndex >= history.Size())
    {
        return out;
    }
    EvidenceHasher hash;
    hash.AddU32(0x4c42434bu);
    hash.AddU16(1u);
    for (std::size_t index = window.BeginOldestIndex;
         index <= window.EndOldestIndex; ++index)
    {
        const auto* frame = history.OldestFirst(index);
        if (!frame)
        {
            return {};
        }
        const std::uint64_t digest = DigestFrame(frame->Source, history.GetSettings());
        if (digest == 0)
        {
            return {};
        }
        if (out.FrameCount == 0)
        {
            out.FirstFrame = frame->Source.Cars.front().Identity.Frame;
        }
        out.LastFrame = frame->Source.Cars.front().Identity.Frame;
        hash.AddU64(digest);
        ++out.FrameCount;
    }
    out.Digest = hash.Digest();
    out.Valid = out.FrameCount == window.FrameCount && out.FrameCount > 0 &&
        out.FirstFrame != 0 && out.LastFrame >= out.FirstFrame && out.Digest != 0;
    return out;
}

} // namespace latebrake::racecraft::telemetry
