#pragma once

#include "Racecraft/PhysicalRaceTelemetryHistory.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

namespace latebrake::racecraft::telemetry
{
inline constexpr std::size_t IncidentCapacity = 256;

enum class IncidentKind : std::uint8_t
{
    ContactBegan,
    ContactEnded,
    NearMissBegan,
    NearMissEnded,
    FollowingRiskBegan,
    FollowingRiskEnded,
    SideBySideBegan,
    SideBySideEnded,
    PredictedContactBegan,
    PredictedContactEnded
};

enum class IncidentSeverity : std::uint8_t
{
    Advisory,
    Elevated,
    High,
    Critical
};

enum class IncidentFault : std::uint8_t
{
    None,
    InvalidSettings,
    InvalidFrame,
    StaleFrame,
    ChangedEpoch,
    ChangedRoster,
    MissingFrame,
    DiscontinuousPhysics
};

struct IncidentSettings final
{
    TelemetrySettings Telemetry{};
    double CriticalOverlapDepthCm = 100.0;
    double HighOverlapDepthCm = 40.0;
    double ElevatedNearMissClearanceCm = 60.0;
    double CriticalTimeToContactSeconds = 0.15;
    double HighTimeToContactSeconds = 0.35;
    double ElevatedTimeToContactSeconds = 0.70;
    double MinimumEpisodeSeconds = 0.0;
    bool RecordContactEnds = true;
    bool RecordNearMissEnds = true;
    bool RecordFollowingRiskEnds = true;
    bool RecordSideBySideEnds = true;
    bool RecordPredictedContactEnds = true;
};

inline bool ValidIncidentSettings(const IncidentSettings& settings) noexcept
{
    return ValidTelemetrySettings(settings.Telemetry) &&
        Finite(settings.CriticalOverlapDepthCm) &&
        settings.CriticalOverlapDepthCm > 0.0 &&
        Finite(settings.HighOverlapDepthCm) &&
        settings.HighOverlapDepthCm > 0.0 &&
        settings.HighOverlapDepthCm <= settings.CriticalOverlapDepthCm &&
        Finite(settings.ElevatedNearMissClearanceCm) &&
        settings.ElevatedNearMissClearanceCm >= 0.0 &&
        Finite(settings.CriticalTimeToContactSeconds) &&
        settings.CriticalTimeToContactSeconds > 0.0 &&
        Finite(settings.HighTimeToContactSeconds) &&
        settings.HighTimeToContactSeconds >= settings.CriticalTimeToContactSeconds &&
        Finite(settings.ElevatedTimeToContactSeconds) &&
        settings.ElevatedTimeToContactSeconds >= settings.HighTimeToContactSeconds &&
        Finite(settings.MinimumEpisodeSeconds) &&
        settings.MinimumEpisodeSeconds >= 0.0;
}

struct IncidentEvent final
{
    IncidentKind Kind = IncidentKind::ContactBegan;
    IncidentSeverity Severity = IncidentSeverity::Advisory;
    int FirstSlot = -1;
    int SecondSlot = -1;
    std::uint64_t FirstActor = 0;
    std::uint64_t SecondActor = 0;
    std::uint64_t Frame = 0;
    double ClockSeconds = 0.0;
    double EpisodeDurationSeconds = 0.0;
    double ForwardSeparationCm = 0.0;
    double LateralSeparationCm = 0.0;
    double LongitudinalClearanceCm = 0.0;
    double LateralClearanceCm = 0.0;
    double ClosingSpeedCmS = 0.0;
    double TimeToContactSeconds = std::numeric_limits<double>::infinity();
    bool ObserverIssuedPenalty = false;
    bool ObserverChangedClassification = false;
    bool ObserverChangedVehicleControl = false;
    bool Valid = false;
};

struct IncidentPairState final
{
    bool Contact = false;
    bool NearMiss = false;
    bool FollowingRisk = false;
    bool SideBySide = false;
    bool PredictedContact = false;
    double ContactBeganSeconds = 0.0;
    double NearMissBeganSeconds = 0.0;
    double FollowingRiskBeganSeconds = 0.0;
    double SideBySideBeganSeconds = 0.0;
    double PredictedContactBeganSeconds = 0.0;
    std::uint64_t FirstActor = 0;
    std::uint64_t SecondActor = 0;
};

struct IncidentSummary final
{
    std::uint64_t AcceptedFrames = 0;
    std::uint64_t RejectedFrames = 0;
    std::uint64_t RosterResets = 0;
    std::uint64_t EpochResets = 0;
    std::uint64_t ContactsBegan = 0;
    std::uint64_t ContactsEnded = 0;
    std::uint64_t NearMissesBegan = 0;
    std::uint64_t NearMissesEnded = 0;
    std::uint64_t FollowingRisksBegan = 0;
    std::uint64_t FollowingRisksEnded = 0;
    std::uint64_t SideBySideBegan = 0;
    std::uint64_t SideBySideEnded = 0;
    std::uint64_t PredictedContactsBegan = 0;
    std::uint64_t PredictedContactsEnded = 0;
    std::uint64_t CriticalEvents = 0;
    std::uint64_t HighEvents = 0;
    std::uint64_t ElevatedEvents = 0;
    std::uint64_t AdvisoryEvents = 0;
    double TotalObservedSeconds = 0.0;
    double ContactSeconds = 0.0;
    double NearMissSeconds = 0.0;
    double FollowingRiskSeconds = 0.0;
    double SideBySideSeconds = 0.0;
    double PredictedContactSeconds = 0.0;
    bool OfficialRaceControlUntouched = true;
    bool VehicleControlsUntouched = true;
};

inline IncidentSeverity SeverityForPair(const PairMetrics& pair,
                                        const IncidentSettings& settings) noexcept
{
    if (!pair.Valid)
    {
        return IncidentSeverity::Advisory;
    }
    if (pair.Overlapping)
    {
        const double longitudinalDepth = std::max(0.0, -pair.LongitudinalClearanceCm);
        const double lateralDepth = std::max(0.0, -pair.LateralClearanceCm);
        const double overlapDepth = std::min(longitudinalDepth, lateralDepth);
        if (overlapDepth >= settings.CriticalOverlapDepthCm)
        {
            return IncidentSeverity::Critical;
        }
        if (overlapDepth >= settings.HighOverlapDepthCm)
        {
            return IncidentSeverity::High;
        }
        return IncidentSeverity::Elevated;
    }
    if (Finite(pair.TimeToContactSeconds))
    {
        if (pair.TimeToContactSeconds <= settings.CriticalTimeToContactSeconds)
        {
            return IncidentSeverity::Critical;
        }
        if (pair.TimeToContactSeconds <= settings.HighTimeToContactSeconds)
        {
            return IncidentSeverity::High;
        }
        if (pair.TimeToContactSeconds <= settings.ElevatedTimeToContactSeconds)
        {
            return IncidentSeverity::Elevated;
        }
    }
    if (pair.NearMiss)
    {
        const double clearance = std::min(pair.LongitudinalClearanceCm,
                                          pair.LateralClearanceCm);
        return clearance <= settings.ElevatedNearMissClearanceCm ?
            IncidentSeverity::Elevated : IncidentSeverity::Advisory;
    }
    if (pair.FollowingGapWarning)
    {
        return pair.ClosingSpeedCmS >= 800.0 ?
            IncidentSeverity::High : IncidentSeverity::Elevated;
    }
    return IncidentSeverity::Advisory;
}

inline bool IsBeginEvent(IncidentKind kind) noexcept
{
    return kind == IncidentKind::ContactBegan ||
        kind == IncidentKind::NearMissBegan ||
        kind == IncidentKind::FollowingRiskBegan ||
        kind == IncidentKind::SideBySideBegan ||
        kind == IncidentKind::PredictedContactBegan;
}

inline bool IsEndEvent(IncidentKind kind) noexcept
{
    return !IsBeginEvent(kind);
}

class PhysicalRaceIncidentAnalyzer final
{
public:
    bool Configure(IncidentSettings settings = {}) noexcept
    {
        if (!ValidIncidentSettings(settings))
        {
            return false;
        }
        Settings = settings;
        Reset();
        return true;
    }

    void Reset() noexcept
    {
        Events = {};
        PairStates = {};
        EventCount = 0;
        NextEvent = 0;
        HasFrame = false;
        Previous = {};
        Summary = {};
        LastFault = IncidentFault::None;
    }

    IncidentFault Observe(const Frame& frame) noexcept
    {
        if (!ValidIncidentSettings(Settings))
        {
            return Reject(IncidentFault::InvalidSettings);
        }
        const auto reviewed = ReviewFrame(frame, Settings.Telemetry);
        if (!reviewed.Valid)
        {
            return Reject(IncidentFault::InvalidFrame);
        }
        if (HasFrame)
        {
            if (!SameFrameEpoch(Previous.Source, reviewed.Source))
            {
                ++Summary.EpochResets;
                ClearEpisodes();
                HasFrame = false;
            }
            else if (!SameRoster(Previous.Source, reviewed.Source))
            {
                ++Summary.RosterResets;
                ClearEpisodes();
                HasFrame = false;
                Previous = {};
                return Reject(IncidentFault::ChangedRoster);
            }
            else
            {
                const std::uint64_t priorFrame = Previous.Source.Cars.front().Identity.Frame;
                const std::uint64_t currentFrame = reviewed.Source.Cars.front().Identity.Frame;
                if (currentFrame <= priorFrame)
                {
                    return Reject(IncidentFault::StaleFrame);
                }
                if (currentFrame != priorFrame + 1)
                {
                    return Reject(IncidentFault::MissingFrame);
                }
                if (!ContiguousFrame(Previous.Source, reviewed.Source,
                                     Settings.Telemetry))
                {
                    return Reject(IncidentFault::DiscontinuousPhysics);
                }
            }
        }
        if (!HasFrame)
        {
            InitializePairIdentities(reviewed);
        }
        Process(reviewed);
        if (HasFrame)
        {
            Summary.TotalObservedSeconds += reviewed.Source.PhysicsClockSeconds -
                Previous.Source.PhysicsClockSeconds;
        }
        Previous = reviewed;
        HasFrame = true;
        ++Summary.AcceptedFrames;
        LastFault = IncidentFault::None;
        return LastFault;
    }

    [[nodiscard]] std::size_t Size() const noexcept
    {
        return EventCount;
    }

    [[nodiscard]] const IncidentEvent* OldestFirst(std::size_t index) const noexcept
    {
        if (index >= EventCount)
        {
            return nullptr;
        }
        const std::size_t oldest =
            (NextEvent + IncidentCapacity - EventCount) % IncidentCapacity;
        return &Events[(oldest + index) % IncidentCapacity];
    }

    [[nodiscard]] const IncidentEvent* NewestFirst(std::size_t index) const noexcept
    {
        return index < EventCount ? OldestFirst(EventCount - 1 - index) : nullptr;
    }

    [[nodiscard]] const IncidentSummary& Snapshot() const noexcept
    {
        return Summary;
    }

    [[nodiscard]] IncidentFault Fault() const noexcept
    {
        return LastFault;
    }

    [[nodiscard]] bool HasActiveContact(int firstSlot, int secondSlot) const noexcept
    {
        const int index = PairIndex(firstSlot, secondSlot);
        return index >= 0 && PairStates[static_cast<std::size_t>(index)].Contact;
    }

    [[nodiscard]] bool HasActiveNearMiss(int firstSlot, int secondSlot) const noexcept
    {
        const int index = PairIndex(firstSlot, secondSlot);
        return index >= 0 && PairStates[static_cast<std::size_t>(index)].NearMiss;
    }

    [[nodiscard]] bool HasActiveFollowingRisk(int firstSlot, int secondSlot) const noexcept
    {
        const int index = PairIndex(firstSlot, secondSlot);
        return index >= 0 && PairStates[static_cast<std::size_t>(index)].FollowingRisk;
    }

private:
    void InitializePairIdentities(const ReviewedFrame& frame) noexcept
    {
        for (int index = 0; index < PairCount; ++index)
        {
            const auto& pair = frame.Pairs[static_cast<std::size_t>(index)];
            auto& state = PairStates[static_cast<std::size_t>(index)];
            state.FirstActor = pair.FirstActor;
            state.SecondActor = pair.SecondActor;
        }
    }

    void Process(const ReviewedFrame& frame) noexcept
    {
        for (int index = 0; index < PairCount; ++index)
        {
            const auto& pair = frame.Pairs[static_cast<std::size_t>(index)];
            auto& state = PairStates[static_cast<std::size_t>(index)];
            if (state.FirstActor == 0)
            {
                state.FirstActor = pair.FirstActor;
                state.SecondActor = pair.SecondActor;
            }
            if (state.FirstActor != pair.FirstActor ||
                state.SecondActor != pair.SecondActor)
            {
                ++Summary.RosterResets;
                state = {};
                state.FirstActor = pair.FirstActor;
                state.SecondActor = pair.SecondActor;
            }
            Transition(frame, pair, state.Contact, pair.Overlapping,
                       state.ContactBeganSeconds,
                       IncidentKind::ContactBegan,
                       IncidentKind::ContactEnded,
                       Settings.RecordContactEnds);
            Transition(frame, pair, state.NearMiss, pair.NearMiss,
                       state.NearMissBeganSeconds,
                       IncidentKind::NearMissBegan,
                       IncidentKind::NearMissEnded,
                       Settings.RecordNearMissEnds);
            Transition(frame, pair, state.FollowingRisk,
                       pair.FollowingGapWarning,
                       state.FollowingRiskBeganSeconds,
                       IncidentKind::FollowingRiskBegan,
                       IncidentKind::FollowingRiskEnded,
                       Settings.RecordFollowingRiskEnds);
            Transition(frame, pair, state.SideBySide, pair.SideBySide,
                       state.SideBySideBeganSeconds,
                       IncidentKind::SideBySideBegan,
                       IncidentKind::SideBySideEnded,
                       Settings.RecordSideBySideEnds);
            Transition(frame, pair, state.PredictedContact,
                       pair.PredictedContact,
                       state.PredictedContactBeganSeconds,
                       IncidentKind::PredictedContactBegan,
                       IncidentKind::PredictedContactEnded,
                       Settings.RecordPredictedContactEnds);
            const double dt = frame.Source.DeltaSeconds;
            if (pair.Overlapping)
            {
                Summary.ContactSeconds += dt;
            }
            if (pair.NearMiss)
            {
                Summary.NearMissSeconds += dt;
            }
            if (pair.FollowingGapWarning)
            {
                Summary.FollowingRiskSeconds += dt;
            }
            if (pair.SideBySide)
            {
                Summary.SideBySideSeconds += dt;
            }
            if (pair.PredictedContact)
            {
                Summary.PredictedContactSeconds += dt;
            }
        }
    }

    void Transition(const ReviewedFrame& frame,
                    const PairMetrics& pair,
                    bool& active,
                    bool current,
                    double& beganSeconds,
                    IncidentKind beginKind,
                    IncidentKind endKind,
                    bool recordEnd) noexcept
    {
        if (!active && current)
        {
            active = true;
            beganSeconds = frame.Source.PhysicsClockSeconds;
            Record(frame, pair, beginKind, 0.0);
            IncrementKind(beginKind);
        }
        else if (active && !current)
        {
            const double duration = std::max(0.0,
                frame.Source.PhysicsClockSeconds - beganSeconds);
            active = false;
            if (recordEnd && duration + Epsilon >= Settings.MinimumEpisodeSeconds)
            {
                Record(frame, pair, endKind, duration);
                IncrementKind(endKind);
            }
            beganSeconds = 0.0;
        }
    }

    void Record(const ReviewedFrame& frame,
                const PairMetrics& pair,
                IncidentKind kind,
                double duration) noexcept
    {
        IncidentEvent event;
        event.Kind = kind;
        event.Severity = SeverityForPair(pair, Settings);
        event.FirstSlot = pair.FirstSlot;
        event.SecondSlot = pair.SecondSlot;
        event.FirstActor = pair.FirstActor;
        event.SecondActor = pair.SecondActor;
        event.Frame = frame.Source.Cars.front().Identity.Frame;
        event.ClockSeconds = frame.Source.PhysicsClockSeconds;
        event.EpisodeDurationSeconds = duration;
        event.ForwardSeparationCm = pair.ForwardSeparationCm;
        event.LateralSeparationCm = pair.LateralSeparationCm;
        event.LongitudinalClearanceCm = pair.LongitudinalClearanceCm;
        event.LateralClearanceCm = pair.LateralClearanceCm;
        event.ClosingSpeedCmS = pair.ClosingSpeedCmS;
        event.TimeToContactSeconds = pair.TimeToContactSeconds;
        event.Valid = pair.Valid && event.FirstActor != 0 &&
            event.SecondActor != 0 && event.Frame != 0 &&
            Finite(event.ClockSeconds) &&
            Finite(event.EpisodeDurationSeconds) &&
            !event.ObserverIssuedPenalty &&
            !event.ObserverChangedClassification &&
            !event.ObserverChangedVehicleControl;
        if (!event.Valid)
        {
            return;
        }
        Events[NextEvent] = event;
        NextEvent = (NextEvent + 1) % IncidentCapacity;
        EventCount = std::min(EventCount + 1, IncidentCapacity);
        switch (event.Severity)
        {
        case IncidentSeverity::Critical:
            ++Summary.CriticalEvents;
            break;
        case IncidentSeverity::High:
            ++Summary.HighEvents;
            break;
        case IncidentSeverity::Elevated:
            ++Summary.ElevatedEvents;
            break;
        case IncidentSeverity::Advisory:
            ++Summary.AdvisoryEvents;
            break;
        }
    }

    void IncrementKind(IncidentKind kind) noexcept
    {
        switch (kind)
        {
        case IncidentKind::ContactBegan:
            ++Summary.ContactsBegan;
            break;
        case IncidentKind::ContactEnded:
            ++Summary.ContactsEnded;
            break;
        case IncidentKind::NearMissBegan:
            ++Summary.NearMissesBegan;
            break;
        case IncidentKind::NearMissEnded:
            ++Summary.NearMissesEnded;
            break;
        case IncidentKind::FollowingRiskBegan:
            ++Summary.FollowingRisksBegan;
            break;
        case IncidentKind::FollowingRiskEnded:
            ++Summary.FollowingRisksEnded;
            break;
        case IncidentKind::SideBySideBegan:
            ++Summary.SideBySideBegan;
            break;
        case IncidentKind::SideBySideEnded:
            ++Summary.SideBySideEnded;
            break;
        case IncidentKind::PredictedContactBegan:
            ++Summary.PredictedContactsBegan;
            break;
        case IncidentKind::PredictedContactEnded:
            ++Summary.PredictedContactsEnded;
            break;
        }
    }

    void ClearEpisodes() noexcept
    {
        PairStates = {};
    }

    IncidentFault Reject(IncidentFault fault) noexcept
    {
        ++Summary.RejectedFrames;
        LastFault = fault;
        return fault;
    }

    IncidentSettings Settings{};
    std::array<IncidentEvent, IncidentCapacity> Events{};
    std::array<IncidentPairState, PairCount> PairStates{};
    std::size_t EventCount = 0;
    std::size_t NextEvent = 0;
    ReviewedFrame Previous{};
    bool HasFrame = false;
    IncidentSummary Summary{};
    IncidentFault LastFault = IncidentFault::None;
};

} // namespace latebrake::racecraft::telemetry
