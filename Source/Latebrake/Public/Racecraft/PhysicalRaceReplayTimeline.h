#pragma once

#include "Racecraft/PhysicalRaceEvidenceDigest.h"
#include "Racecraft/PhysicalRaceIncidentAnalysis.h"
#include "Racecraft/PhysicalRacePassAnalysis.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace latebrake::racecraft::telemetry
{
inline constexpr std::size_t ReplayBookmarkCapacity = 192;

enum class ReplayBookmarkKind : std::uint8_t
{
    Contact,
    NearMiss,
    FollowingRisk,
    SideBySide,
    PredictedContact,
    PassAttempt,
    PassCompleted,
    PassAborted,
    ManualObservation
};

struct ReplayBookmark final
{
    ReplayBookmarkKind Kind = ReplayBookmarkKind::ManualObservation;
    std::uint64_t Frame = 0;
    double ClockSeconds = 0.0;
    int FirstSlot = -1;
    int SecondSlot = -1;
    std::uint64_t FirstActor = 0;
    std::uint64_t SecondActor = 0;
    IncidentSeverity Severity = IncidentSeverity::Advisory;
    std::uint64_t SourceDigest = 0;
    bool OfficialRaceStateUntouched = true;
    bool VehicleControlUntouched = true;
    bool Valid = false;
};

struct ReplaySeekResult final
{
    InterpolatedFrame Sample{};
    std::optional<ReplayBookmark> PreviousBookmark{};
    std::optional<ReplayBookmark> NextBookmark{};
    double RequestedClockSeconds = 0.0;
    double DistanceFromPreviousBookmarkSeconds = 0.0;
    double DistanceToNextBookmarkSeconds = 0.0;
    bool Valid = false;
};

class PhysicalRaceReplayTimeline final
{
public:
    void Reset() noexcept
    {
        Bookmarks = {};
        Count = 0;
        Next = 0;
        SourceSession = 0;
        SourceRevision = 0;
        SourceRoster = {};
    }

    bool Bind(const PhysicalRaceTelemetryHistory& history) noexcept
    {
        Reset();
        const auto window = history.WholeWindow();
        if (!window.Valid)
        {
            return false;
        }
        const auto* first = history.OldestFirst(0);
        if (!first)
        {
            return false;
        }
        SourceSession = first->Source.Cars.front().Identity.Session;
        SourceRevision = first->Source.Cars.front().Identity.SessionRevision;
        SourceRoster = ActorRoster(first->Source);
        return SourceSession != 0 && SourceRevision != 0;
    }

    bool ImportIncidents(const PhysicalRaceTelemetryHistory& history,
                         const PhysicalRaceIncidentAnalyzer& incidents) noexcept
    {
        if (!Compatible(history))
        {
            return false;
        }
        for (std::size_t index = 0; index < incidents.Size(); ++index)
        {
            const auto* event = incidents.OldestFirst(index);
            if (!event || !event->Valid || IsEndEvent(event->Kind))
            {
                continue;
            }
            ReplayBookmark bookmark;
            bookmark.Kind = BookmarkKind(event->Kind);
            bookmark.Frame = event->Frame;
            bookmark.ClockSeconds = event->ClockSeconds;
            bookmark.FirstSlot = event->FirstSlot;
            bookmark.SecondSlot = event->SecondSlot;
            bookmark.FirstActor = event->FirstActor;
            bookmark.SecondActor = event->SecondActor;
            bookmark.Severity = event->Severity;
            // Event rings may retain records older than the bounded telemetry
            // history. Those records are no longer seekable and are skipped;
            // a retained frame that fails authentication is still fatal.
            if (!history.FindFrame(bookmark.Frame))
            {
                continue;
            }
            if (!FinalizeBookmark(history, bookmark))
            {
                return false;
            }
            Add(bookmark);
        }
        SortBookmarks();
        return true;
    }

    bool ImportPasses(const PhysicalRaceTelemetryHistory& history,
                      const PhysicalRacePassAnalyzer& passes) noexcept
    {
        if (!Compatible(history))
        {
            return false;
        }
        for (std::size_t index = 0; index < passes.Size(); ++index)
        {
            const auto* event = passes.OldestFirst(index);
            if (!event || !event->Valid)
            {
                continue;
            }
            ReplayBookmark bookmark;
            bookmark.Kind = event->Kind == PassEventKind::PassCompleted ?
                ReplayBookmarkKind::PassCompleted :
                (event->Kind == PassEventKind::AttemptAborted ?
                    ReplayBookmarkKind::PassAborted : ReplayBookmarkKind::PassAttempt);
            bookmark.Frame = event->Frame;
            bookmark.ClockSeconds = event->ClockSeconds;
            bookmark.FirstSlot = event->AttackerSlot;
            bookmark.SecondSlot = event->DefenderSlot;
            bookmark.FirstActor = event->AttackerActor;
            bookmark.SecondActor = event->DefenderActor;
            bookmark.Severity = event->Kind == PassEventKind::PassCompleted ?
                IncidentSeverity::Elevated : IncidentSeverity::Advisory;
            // Event rings may retain records older than the bounded telemetry
            // history. Those records are no longer seekable and are skipped;
            // a retained frame that fails authentication is still fatal.
            if (!history.FindFrame(bookmark.Frame))
            {
                continue;
            }
            if (!FinalizeBookmark(history, bookmark))
            {
                return false;
            }
            Add(bookmark);
        }
        SortBookmarks();
        return true;
    }

    bool AddManualObservation(const PhysicalRaceTelemetryHistory& history,
                              std::uint64_t frame,
                              int firstSlot = -1,
                              int secondSlot = -1) noexcept
    {
        if (!Compatible(history))
        {
            return false;
        }
        const auto* reviewed = history.FindFrame(frame);
        if (!reviewed)
        {
            return false;
        }
        ReplayBookmark bookmark;
        bookmark.Kind = ReplayBookmarkKind::ManualObservation;
        bookmark.Frame = frame;
        bookmark.ClockSeconds = reviewed->Source.PhysicsClockSeconds;
        bookmark.FirstSlot = firstSlot;
        bookmark.SecondSlot = secondSlot;
        if (firstSlot >= 0 && firstSlot < FleetSize)
        {
            bookmark.FirstActor = reviewed->Source.Cars[
                static_cast<std::size_t>(firstSlot)].Identity.Actor;
        }
        if (secondSlot >= 0 && secondSlot < FleetSize)
        {
            bookmark.SecondActor = reviewed->Source.Cars[
                static_cast<std::size_t>(secondSlot)].Identity.Actor;
        }
        if (!FinalizeBookmark(history, bookmark))
        {
            return false;
        }
        Add(bookmark);
        SortBookmarks();
        return true;
    }

    [[nodiscard]] ReplaySeekResult Seek(const PhysicalRaceTelemetryHistory& history,
                                        double clockSeconds) const noexcept
    {
        ReplaySeekResult out;
        if (!Compatible(history) || !Finite(clockSeconds))
        {
            return out;
        }
        const auto sample = history.SampleAtClock(clockSeconds);
        if (!sample || !sample->Valid)
        {
            return out;
        }
        out.Sample = *sample;
        out.RequestedClockSeconds = clockSeconds;
        const ReplayBookmark* previous = nullptr;
        const ReplayBookmark* next = nullptr;
        for (std::size_t index = 0; index < Count; ++index)
        {
            const auto* bookmark = OldestFirst(index);
            if (!bookmark)
            {
                continue;
            }
            if (bookmark->ClockSeconds <= clockSeconds)
            {
                previous = bookmark;
            }
            if (!next && bookmark->ClockSeconds >= clockSeconds)
            {
                next = bookmark;
            }
        }
        if (previous)
        {
            out.PreviousBookmark = *previous;
            out.DistanceFromPreviousBookmarkSeconds =
                std::max(0.0, clockSeconds - previous->ClockSeconds);
        }
        if (next)
        {
            out.NextBookmark = *next;
            out.DistanceToNextBookmarkSeconds =
                std::max(0.0, next->ClockSeconds - clockSeconds);
        }
        out.Valid = out.Sample.Valid && Finite(out.RequestedClockSeconds) &&
            Finite(out.DistanceFromPreviousBookmarkSeconds) &&
            Finite(out.DistanceToNextBookmarkSeconds);
        return out;
    }

    [[nodiscard]] std::size_t Size() const noexcept
    {
        return Count;
    }

    [[nodiscard]] const ReplayBookmark* OldestFirst(std::size_t index) const noexcept
    {
        if (index >= Count)
        {
            return nullptr;
        }
        const std::size_t oldest =
            (Next + ReplayBookmarkCapacity - Count) % ReplayBookmarkCapacity;
        return &Bookmarks[(oldest + index) % ReplayBookmarkCapacity];
    }

private:
    static ReplayBookmarkKind BookmarkKind(IncidentKind kind) noexcept
    {
        switch (kind)
        {
        case IncidentKind::ContactBegan:
        case IncidentKind::ContactEnded:
            return ReplayBookmarkKind::Contact;
        case IncidentKind::NearMissBegan:
        case IncidentKind::NearMissEnded:
            return ReplayBookmarkKind::NearMiss;
        case IncidentKind::FollowingRiskBegan:
        case IncidentKind::FollowingRiskEnded:
            return ReplayBookmarkKind::FollowingRisk;
        case IncidentKind::SideBySideBegan:
        case IncidentKind::SideBySideEnded:
            return ReplayBookmarkKind::SideBySide;
        case IncidentKind::PredictedContactBegan:
        case IncidentKind::PredictedContactEnded:
            return ReplayBookmarkKind::PredictedContact;
        }
        return ReplayBookmarkKind::ManualObservation;
    }

    bool Compatible(const PhysicalRaceTelemetryHistory& history) const noexcept
    {
        if (history.Empty() || SourceSession == 0 || SourceRevision == 0)
        {
            return false;
        }
        const auto* first = history.OldestFirst(0);
        return first &&
            first->Source.Cars.front().Identity.Session == SourceSession &&
            first->Source.Cars.front().Identity.SessionRevision == SourceRevision &&
            ActorRoster(first->Source) == SourceRoster;
    }

    bool FinalizeBookmark(const PhysicalRaceTelemetryHistory& history,
                          ReplayBookmark& bookmark) const noexcept
    {
        const auto* source = history.FindFrame(bookmark.Frame);
        if (!source || !source->Valid)
        {
            return false;
        }
        if (std::abs(source->Source.PhysicsClockSeconds - bookmark.ClockSeconds) >
            history.GetSettings().MaximumClockSkewSeconds + Epsilon)
        {
            return false;
        }
        bookmark.SourceDigest = DigestFrame(source->Source, history.GetSettings());
        bookmark.Valid = bookmark.Frame != 0 && bookmark.SourceDigest != 0 &&
            Finite(bookmark.ClockSeconds) &&
            bookmark.OfficialRaceStateUntouched && bookmark.VehicleControlUntouched;
        return bookmark.Valid;
    }

    void Add(const ReplayBookmark& bookmark) noexcept
    {
        Bookmarks[Next] = bookmark;
        Next = (Next + 1) % ReplayBookmarkCapacity;
        Count = std::min(Count + 1, ReplayBookmarkCapacity);
    }

    void SortBookmarks() noexcept
    {
        std::array<ReplayBookmark, ReplayBookmarkCapacity> ordered{};
        for (std::size_t index = 0; index < Count; ++index)
        {
            const auto* bookmark = OldestFirst(index);
            if (bookmark)
            {
                ordered[index] = *bookmark;
            }
        }
        std::stable_sort(ordered.begin(), ordered.begin() +
            static_cast<std::ptrdiff_t>(Count),
            [](const ReplayBookmark& a, const ReplayBookmark& b)
            {
                if (a.ClockSeconds == b.ClockSeconds)
                {
                    return static_cast<int>(a.Kind) < static_cast<int>(b.Kind);
                }
                return a.ClockSeconds < b.ClockSeconds;
            });
        Bookmarks = {};
        Next = 0;
        const std::size_t oldCount = Count;
        Count = 0;
        for (std::size_t index = 0; index < oldCount; ++index)
        {
            Add(ordered[index]);
        }
    }

    std::array<ReplayBookmark, ReplayBookmarkCapacity> Bookmarks{};
    std::size_t Count = 0;
    std::size_t Next = 0;
    std::uint64_t SourceSession = 0;
    std::uint64_t SourceRevision = 0;
    std::array<std::uint64_t, FleetSize> SourceRoster{};
};

} // namespace latebrake::racecraft::telemetry
