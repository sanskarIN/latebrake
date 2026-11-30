#pragma once

#include "Racecraft/PhysicalRaceConsistencyAnalysis.h"
#include "Racecraft/PhysicalRaceDriverCoach.h"
#include "Racecraft/PhysicalRaceEvidenceDigest.h"
#include "Racecraft/PhysicalRaceIncidentAnalysis.h"
#include "Racecraft/PhysicalRaceOrderAnalysis.h"
#include "Racecraft/PhysicalRacePaceTrend.h"
#include "Racecraft/PhysicalRacePackAnalysis.h"
#include "Racecraft/PhysicalRacePassAnalysis.h"
#include "Racecraft/PhysicalRaceReplayTimeline.h"
#include "Racecraft/PhysicalRaceSessionHealth.h"
#include "Racecraft/PhysicalRaceTelemetryQuality.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::racecraft::telemetry
{
struct SessionReviewSettings final
{
    TelemetrySettings Telemetry{};
    IncidentSettings Incidents{};
    PassSettings Passes{};
    PackSettings Packs{};
    HealthSettings Health{};
    ConsistencySettings Consistency{};
    OrderSettings Order{};
    PaceTrendSettings Pace{};
    TelemetryQualitySettings Quality{};
    CoachSettings Coach{};
    std::size_t MinimumReviewFrames = 12;
};

inline bool ValidSessionReviewSettings(const SessionReviewSettings& settings) noexcept
{
    return ValidTelemetrySettings(settings.Telemetry) &&
        ValidIncidentSettings(settings.Incidents) &&
        ValidPassSettings(settings.Passes) &&
        ValidPackSettings(settings.Packs) &&
        ValidHealthSettings(settings.Health) &&
        ValidConsistencySettings(settings.Consistency) &&
        ValidOrderSettings(settings.Order) &&
        ValidPaceTrendSettings(settings.Pace) &&
        ValidTelemetryQualitySettings(settings.Quality) &&
        ValidCoachSettings(settings.Coach) &&
        settings.MinimumReviewFrames >= settings.Order.MinimumWindowFrames &&
        settings.MinimumReviewFrames >= settings.Pace.MinimumFrames &&
        settings.MinimumReviewFrames >= settings.Quality.MinimumFrames &&
        settings.MinimumReviewFrames <= TelemetryHistoryCapacity;
}

struct SessionReview final
{
    HistoryWindow Window{};
    FleetHistoryStats Fleet{};
    PackWindowStats Packs{};
    SessionHealth Health{};
    FleetConsistency Consistency{};
    ObservedOrderWindowStats Order{};
    FleetPaceTrend Pace{};
    SessionTelemetryQuality Quality{};
    EvidenceManifest Evidence{};
    IncidentSummary Incidents{};
    PassSummary Passes{};
    std::array<DriverCoachSnapshot, FleetSize> Coach{};
    std::size_t ReplayBookmarks = 0;
    std::uint64_t AcceptedFrames = 0;
    std::uint64_t RejectedFrames = 0;
    bool EvidenceChainStable = false;
    bool ObserverReadOnly = true;
    bool OfficialClassificationUntouched = true;
    bool VehicleControlUntouched = true;
    bool Valid = false;
};

class PhysicalRaceSessionReviewer final
{
public:
    bool Configure(SessionReviewSettings settings = {}) noexcept
    {
        if (!ValidSessionReviewSettings(settings))
        {
            return false;
        }
        Settings = settings;
        if (!History.Configure(settings.Telemetry) ||
            !Incidents.Configure(settings.Incidents) ||
            !Passes.Configure(settings.Passes, settings.Telemetry))
        {
            return false;
        }
        Replay.Reset();
        ResetReview();
        return true;
    }

    void Reset() noexcept
    {
        History.Reset();
        Incidents.Reset();
        Passes.Reset();
        Replay.Reset();
        ResetReview();
    }

    bool Observe(const Frame& frame) noexcept
    {
        const auto historyFault = History.Append(frame);
        if (historyFault != HistoryFault::None)
        {
            ++RejectedObservations;
            return false;
        }
        const auto incidentFault = Incidents.Observe(frame);
        if (incidentFault != IncidentFault::None)
        {
            ++RejectedObservations;
            return false;
        }
        if (!Passes.Observe(frame))
        {
            ++RejectedObservations;
            return false;
        }
        ++AcceptedObservations;
        return true;
    }

    [[nodiscard]] SessionReview BuildReview() noexcept
    {
        SessionReview out;
        const auto window = History.WholeWindow();
        if (!window.Valid || window.FrameCount < Settings.MinimumReviewFrames)
        {
            Current = out;
            return out;
        }
        out.Window = window;
        out.Fleet = History.AnalyzeFleet(window);
        out.Packs = AnalyzePackWindow(History, window, Settings.Packs);
        out.Health = AnalyzeSessionHealth(History, window, Settings.Health);
        out.Consistency = AnalyzeFleetConsistency(
            History, window, Settings.Consistency);
        out.Order = AnalyzeObservedOrderWindow(History, window, Settings.Order);
        out.Pace = AnalyzeFleetPaceTrend(History, window, Settings.Pace);
        out.Quality = AnalyzeSessionTelemetryQuality(History, window, Settings.Quality);
        out.Evidence = BuildEvidenceManifest(History, window);
        out.Incidents = Incidents.Snapshot();
        out.Passes = Passes.Snapshot();
        if (!out.Fleet.Valid || !out.Packs.Valid || !out.Health.Valid ||
            !out.Consistency.Valid || !out.Order.Valid || !out.Pace.Valid ||
            !out.Quality.Valid || !out.Evidence.Valid)
        {
            Current = {};
            return Current;
        }
        if (!Replay.Bind(History) ||
            !Replay.ImportIncidents(History, Incidents) ||
            !Replay.ImportPasses(History, Passes))
        {
            Current = {};
            return Current;
        }
        for (int slot = 0; slot < FleetSize; ++slot)
        {
            const auto* latest = History.NewestFirst(0);
            if (!latest)
            {
                Current = {};
                return Current;
            }
            out.Coach[static_cast<std::size_t>(slot)] =
                BuildDriverCoachSnapshot(*latest, slot,
                    Settings.Packs, Settings.Coach);
            if (!out.Coach[static_cast<std::size_t>(slot)].Valid)
            {
                Current = {};
                return Current;
            }
        }
        out.ReplayBookmarks = Replay.Size();
        out.AcceptedFrames = AcceptedObservations;
        out.RejectedFrames = RejectedObservations;
        out.EvidenceChainStable = out.Evidence.ContinuousFrames &&
            out.Evidence.StableRoster && out.Evidence.ChainDigest != 0;
        out.OfficialClassificationUntouched =
            out.Fleet.OfficialRaceStateUntouched &&
            out.Order.OfficialClassificationUntouched &&
            out.Pace.OfficialClassificationUntouched &&
            out.Incidents.OfficialRaceControlUntouched &&
            out.Passes.OfficialClassificationUntouched;
        out.VehicleControlUntouched =
            out.Fleet.EngineControlUntouched &&
            out.Order.VehicleControlsUntouched &&
            out.Pace.VehicleControlsUntouched &&
            out.Incidents.VehicleControlsUntouched &&
            out.Passes.VehicleControlsUntouched;
        out.ObserverReadOnly = out.Evidence.ObserverReadOnly &&
            out.Quality.ObserverReadOnly &&
            out.OfficialClassificationUntouched &&
            out.VehicleControlUntouched;
        for (const auto& coach : out.Coach)
        {
            out.ObserverReadOnly = out.ObserverReadOnly && coach.ReadOnlyAdvice;
        }
        out.Valid = out.ObserverReadOnly && out.EvidenceChainStable &&
            out.AcceptedFrames >= Settings.MinimumReviewFrames &&
            out.Window.FrameCount == History.Size();
        Current = out;
        return Current;
    }

    [[nodiscard]] const SessionReview& Review() const noexcept
    {
        return Current;
    }

    [[nodiscard]] const PhysicalRaceTelemetryHistory& GetHistory() const noexcept
    {
        return History;
    }

    [[nodiscard]] const PhysicalRaceIncidentAnalyzer& GetIncidents() const noexcept
    {
        return Incidents;
    }

    [[nodiscard]] const PhysicalRacePassAnalyzer& GetPasses() const noexcept
    {
        return Passes;
    }

    [[nodiscard]] const PhysicalRaceReplayTimeline& GetReplay() const noexcept
    {
        return Replay;
    }

    [[nodiscard]] std::uint64_t Accepted() const noexcept
    {
        return AcceptedObservations;
    }

    [[nodiscard]] std::uint64_t Rejected() const noexcept
    {
        return RejectedObservations;
    }

private:
    void ResetReview() noexcept
    {
        Current = {};
        AcceptedObservations = 0;
        RejectedObservations = 0;
    }

    SessionReviewSettings Settings{};
    PhysicalRaceTelemetryHistory History{};
    PhysicalRaceIncidentAnalyzer Incidents{};
    PhysicalRacePassAnalyzer Passes{};
    PhysicalRaceReplayTimeline Replay{};
    SessionReview Current{};
    std::uint64_t AcceptedObservations = 0;
    std::uint64_t RejectedObservations = 0;
};

} // namespace latebrake::racecraft::telemetry
