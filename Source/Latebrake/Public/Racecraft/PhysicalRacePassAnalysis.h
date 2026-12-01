#pragma once

#include "Racecraft/PhysicalRaceTelemetryHistory.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::racecraft::telemetry
{
inline constexpr std::size_t PassEventCapacity = 128;

enum class PassStage : std::uint8_t
{
    Idle,
    Closing,
    SideBySide,
    Clearing
};

enum class PassEventKind : std::uint8_t
{
    AttemptBegan,
    SideBySideEstablished,
    PassCompleted,
    AttemptAborted
};

struct PassSettings final
{
    double MaximumAttemptDistanceCm = 1400.0;
    double MinimumClosingSpeedCmS = 80.0;
    double MinimumSideBySideSeconds = 0.10;
    double MinimumClearanceAfterPassCm = 350.0;
    double MaximumLateralOffsetForPassCm = 700.0;
    double MaximumAttemptSeconds = 8.0;
    double AbortSeparationCm = 2200.0;
    double MinimumProgressDeltaCm = 50.0;
};

inline bool ValidPassSettings(const PassSettings& settings) noexcept
{
    return Finite(settings.MaximumAttemptDistanceCm) &&
        settings.MaximumAttemptDistanceCm > 0.0 &&
        Finite(settings.MinimumClosingSpeedCmS) &&
        settings.MinimumClosingSpeedCmS > 0.0 &&
        Finite(settings.MinimumSideBySideSeconds) &&
        settings.MinimumSideBySideSeconds >= 0.0 &&
        Finite(settings.MinimumClearanceAfterPassCm) &&
        settings.MinimumClearanceAfterPassCm > 0.0 &&
        Finite(settings.MaximumLateralOffsetForPassCm) &&
        settings.MaximumLateralOffsetForPassCm > 0.0 &&
        Finite(settings.MaximumAttemptSeconds) &&
        settings.MaximumAttemptSeconds > 0.0 &&
        Finite(settings.AbortSeparationCm) &&
        settings.AbortSeparationCm >= settings.MaximumAttemptDistanceCm &&
        Finite(settings.MinimumProgressDeltaCm) &&
        settings.MinimumProgressDeltaCm >= 0.0;
}

struct PassPairState final
{
    PassStage Stage = PassStage::Idle;
    int AttackerSlot = -1;
    int DefenderSlot = -1;
    std::uint64_t AttackerActor = 0;
    std::uint64_t DefenderActor = 0;
    double AttemptBeganSeconds = 0.0;
    double SideBySideBeganSeconds = 0.0;
    double SideBySideAccumulatedSeconds = 0.0;
    double ClosestCenterDistanceCm = std::numeric_limits<double>::infinity();
    double MaximumClosingSpeedCmS = 0.0;
    double StartAttackerProgressCm = 0.0;
    double StartDefenderProgressCm = 0.0;
};

struct PassEvent final
{
    PassEventKind Kind = PassEventKind::AttemptBegan;
    int AttackerSlot = -1;
    int DefenderSlot = -1;
    std::uint64_t AttackerActor = 0;
    std::uint64_t DefenderActor = 0;
    std::uint64_t Frame = 0;
    double ClockSeconds = 0.0;
    double AttemptDurationSeconds = 0.0;
    double SideBySideDurationSeconds = 0.0;
    double ClosestCenterDistanceCm = std::numeric_limits<double>::infinity();
    double MaximumClosingSpeedCmS = 0.0;
    double FinalForwardClearanceCm = 0.0;
    double AttackerProgressDeltaCm = 0.0;
    double DefenderProgressDeltaCm = 0.0;
    bool ObserverChangedThrottle = false;
    bool ObserverChangedBrake = false;
    bool ObserverChangedSteering = false;
    bool OfficialPositionAwarded = false;
    bool Valid = false;
};

struct PassSummary final
{
    std::uint64_t Attempts = 0;
    std::uint64_t SideBySideEpisodes = 0;
    std::uint64_t CompletedPasses = 0;
    std::uint64_t AbortedAttempts = 0;
    std::array<std::uint64_t, FleetSize> PassesByCar{};
    std::array<std::uint64_t, FleetSize> PassedByCar{};
    std::array<std::uint64_t, FleetSize> AttemptsByCar{};
    double TotalSideBySideSeconds = 0.0;
    double LongestSideBySideSeconds = 0.0;
    double MeanCompletedPassSeconds = 0.0;
    bool VehicleControlsUntouched = true;
    bool OfficialClassificationUntouched = true;
};

inline bool CandidatePassPair(const PairMetrics& pair,
                              const CarSample& first,
                              const CarSample& second,
                              const PassSettings& settings) noexcept
{
    return pair.Valid &&
        std::abs(pair.ForwardSeparationCm) <= settings.MaximumAttemptDistanceCm &&
        std::abs(pair.LateralSeparationCm) <= settings.MaximumLateralOffsetForPassCm &&
        first.Identity.Actor != second.Identity.Actor;
}

class PhysicalRacePassAnalyzer final
{
public:
    bool Configure(PassSettings settings = {},
                   TelemetrySettings telemetry = {}) noexcept
    {
        if (!ValidPassSettings(settings) || !ValidTelemetrySettings(telemetry))
        {
            return false;
        }
        Settings = settings;
        Telemetry = telemetry;
        Reset();
        return true;
    }

    void Reset() noexcept
    {
        States = {};
        Events = {};
        Count = 0;
        Next = 0;
        HasFrame = false;
        Previous = {};
        Summary = {};
        CompletedDurationTotal = 0.0;
    }

    bool Observe(const Frame& frame) noexcept
    {
        const auto reviewed = ReviewFrame(frame, Telemetry);
        if (!reviewed.Valid)
        {
            return false;
        }
        if (HasFrame)
        {
            if (!SameFrameEpoch(Previous.Source, reviewed.Source) ||
                !SameRoster(Previous.Source, reviewed.Source) ||
                !ContiguousFrame(Previous.Source, reviewed.Source, Telemetry))
            {
                ClearAttempts();
                Previous = reviewed;
                HasFrame = true;
                return false;
            }
        }
        for (int pairIndex = 0; pairIndex < PairCount; ++pairIndex)
        {
            ProcessPair(reviewed, pairIndex);
        }
        Previous = reviewed;
        HasFrame = true;
        return true;
    }

    [[nodiscard]] const PassSummary& Snapshot() const noexcept
    {
        return Summary;
    }

    [[nodiscard]] std::size_t Size() const noexcept
    {
        return Count;
    }

    [[nodiscard]] const PassEvent* OldestFirst(std::size_t index) const noexcept
    {
        if (index >= Count)
        {
            return nullptr;
        }
        const std::size_t oldest =
            (Next + PassEventCapacity - Count) % PassEventCapacity;
        return &Events[(oldest + index) % PassEventCapacity];
    }

    [[nodiscard]] PassStage StageFor(int firstSlot, int secondSlot) const noexcept
    {
        const int index = PairIndex(firstSlot, secondSlot);
        return index >= 0 ? States[static_cast<std::size_t>(index)].Stage : PassStage::Idle;
    }

private:
    void ProcessPair(const ReviewedFrame& frame, int pairIndex) noexcept
    {
        auto& state = States[static_cast<std::size_t>(pairIndex)];
        const auto& pair = frame.Pairs[static_cast<std::size_t>(pairIndex)];
        const auto& first = frame.Source.Cars[static_cast<std::size_t>(pair.FirstSlot)];
        const auto& second = frame.Source.Cars[static_cast<std::size_t>(pair.SecondSlot)];
        if (state.Stage != PassStage::Idle &&
            (state.AttackerActor == 0 || state.DefenderActor == 0 ||
             (state.AttackerActor != first.Identity.Actor &&
              state.AttackerActor != second.Identity.Actor)))
        {
            Abort(frame, state, pair);
            state = {};
        }
        switch (state.Stage)
        {
        case PassStage::Idle:
            TryBegin(frame, pair, first, second, state);
            break;
        case PassStage::Closing:
            UpdateClosing(frame, pair, state);
            break;
        case PassStage::SideBySide:
            UpdateSideBySide(frame, pair, state);
            break;
        case PassStage::Clearing:
            UpdateClearing(frame, pair, state);
            break;
        }
    }

    void TryBegin(const ReviewedFrame& frame,
                  const PairMetrics& pair,
                  const CarSample& first,
                  const CarSample& second,
                  PassPairState& state) noexcept
    {
        if (!CandidatePassPair(pair, first, second, Settings) ||
            pair.Overlapping || pair.SideBySide)
        {
            return;
        }
        const CarSample* attacker = nullptr;
        const CarSample* defender = nullptr;
        double closing = 0.0;
        if (pair.ForwardSeparationCm > 0.0 &&
            pair.RelativeForwardSpeedCmS < -Settings.MinimumClosingSpeedCmS)
        {
            attacker = &first;
            defender = &second;
            closing = -pair.RelativeForwardSpeedCmS;
        }
        else if (pair.ForwardSeparationCm < 0.0 &&
                 pair.RelativeForwardSpeedCmS > Settings.MinimumClosingSpeedCmS)
        {
            attacker = &second;
            defender = &first;
            closing = pair.RelativeForwardSpeedCmS;
        }
        if (!attacker || !defender)
        {
            return;
        }
        state.Stage = PassStage::Closing;
        state.AttackerSlot = attacker->Identity.Slot;
        state.DefenderSlot = defender->Identity.Slot;
        state.AttackerActor = attacker->Identity.Actor;
        state.DefenderActor = defender->Identity.Actor;
        state.AttemptBeganSeconds = frame.Source.PhysicsClockSeconds;
        state.ClosestCenterDistanceCm = pair.CenterDistanceCm;
        state.MaximumClosingSpeedCmS = closing;
        state.StartAttackerProgressCm = attacker->TrackDistanceCm;
        state.StartDefenderProgressCm = defender->TrackDistanceCm;
        Record(frame, pair, state, PassEventKind::AttemptBegan);
        ++Summary.Attempts;
        ++Summary.AttemptsByCar[static_cast<std::size_t>(state.AttackerSlot)];
    }

    void UpdateClosing(const ReviewedFrame& frame,
                       const PairMetrics& pair,
                       PassPairState& state) noexcept
    {
        UpdateExtrema(pair, state);
        if (Expired(frame, pair, state))
        {
            Abort(frame, state, pair);
            state = {};
            return;
        }
        if (pair.SideBySide)
        {
            state.Stage = PassStage::SideBySide;
            state.SideBySideBeganSeconds = frame.Source.PhysicsClockSeconds;
            state.SideBySideAccumulatedSeconds = 0.0;
            Record(frame, pair, state, PassEventKind::SideBySideEstablished);
            ++Summary.SideBySideEpisodes;
        }
    }

    void UpdateSideBySide(const ReviewedFrame& frame,
                          const PairMetrics& pair,
                          PassPairState& state) noexcept
    {
        UpdateExtrema(pair, state);
        state.SideBySideAccumulatedSeconds += frame.Source.DeltaSeconds;
        if (Expired(frame, pair, state))
        {
            Abort(frame, state, pair);
            state = {};
            return;
        }
        const auto& attacker =
            frame.Source.Cars[static_cast<std::size_t>(state.AttackerSlot)];
        const auto& defender =
            frame.Source.Cars[static_cast<std::size_t>(state.DefenderSlot)];
        const double attackerAhead = attacker.TrackDistanceCm - defender.TrackDistanceCm;
        if (!pair.SideBySide &&
            attackerAhead > Settings.MinimumClearanceAfterPassCm &&
            state.SideBySideAccumulatedSeconds + Epsilon >=
                Settings.MinimumSideBySideSeconds)
        {
            state.Stage = PassStage::Clearing;
        }
        else if (!pair.SideBySide && attackerAhead < -Settings.MaximumAttemptDistanceCm)
        {
            Abort(frame, state, pair);
            state = {};
        }
    }

    void UpdateClearing(const ReviewedFrame& frame,
                        const PairMetrics& pair,
                        PassPairState& state) noexcept
    {
        UpdateExtrema(pair, state);
        if (Expired(frame, pair, state))
        {
            Abort(frame, state, pair);
            state = {};
            return;
        }
        const auto& attacker =
            frame.Source.Cars[static_cast<std::size_t>(state.AttackerSlot)];
        const auto& defender =
            frame.Source.Cars[static_cast<std::size_t>(state.DefenderSlot)];
        const double clearance = attacker.TrackDistanceCm - defender.TrackDistanceCm;
        const double attackerProgress = attacker.TrackDistanceCm - state.StartAttackerProgressCm;
        if (clearance >= Settings.MinimumClearanceAfterPassCm &&
            attackerProgress >= Settings.MinimumProgressDeltaCm &&
            state.SideBySideAccumulatedSeconds + Epsilon >= Settings.MinimumSideBySideSeconds)
        {
            Record(frame, pair, state, PassEventKind::PassCompleted);
            ++Summary.CompletedPasses;
            ++Summary.PassesByCar[static_cast<std::size_t>(state.AttackerSlot)];
            ++Summary.PassedByCar[static_cast<std::size_t>(state.DefenderSlot)];
            Summary.TotalSideBySideSeconds += state.SideBySideAccumulatedSeconds;
            Summary.LongestSideBySideSeconds =
                std::max(Summary.LongestSideBySideSeconds,
                         state.SideBySideAccumulatedSeconds);
            const double duration = frame.Source.PhysicsClockSeconds -
                state.AttemptBeganSeconds;
            CompletedDurationTotal += duration;
            Summary.MeanCompletedPassSeconds = CompletedDurationTotal /
                static_cast<double>(Summary.CompletedPasses);
            state = {};
        }
        else if (clearance < -Settings.MaximumAttemptDistanceCm)
        {
            Abort(frame, state, pair);
            state = {};
        }
    }

    bool Expired(const ReviewedFrame& frame,
                 const PairMetrics& pair,
                 const PassPairState& state) const noexcept
    {
        return frame.Source.PhysicsClockSeconds - state.AttemptBeganSeconds >
                Settings.MaximumAttemptSeconds ||
            std::abs(pair.ForwardSeparationCm) > Settings.AbortSeparationCm ||
            std::abs(pair.LateralSeparationCm) > Settings.MaximumLateralOffsetForPassCm * 1.5 ||
            pair.Overlapping;
    }

    void UpdateExtrema(const PairMetrics& pair,
                       PassPairState& state) noexcept
    {
        state.ClosestCenterDistanceCm =
            std::min(state.ClosestCenterDistanceCm, pair.CenterDistanceCm);
        state.MaximumClosingSpeedCmS =
            std::max(state.MaximumClosingSpeedCmS, pair.ClosingSpeedCmS);
    }

    void Abort(const ReviewedFrame& frame,
               PassPairState& state,
               const PairMetrics& pair) noexcept
    {
        if (state.Stage == PassStage::Idle)
        {
            return;
        }
        Record(frame, pair, state, PassEventKind::AttemptAborted);
        ++Summary.AbortedAttempts;
        Summary.TotalSideBySideSeconds += state.SideBySideAccumulatedSeconds;
        Summary.LongestSideBySideSeconds =
            std::max(Summary.LongestSideBySideSeconds,
                     state.SideBySideAccumulatedSeconds);
    }

    void Record(const ReviewedFrame& frame,
                const PairMetrics& pair,
                const PassPairState& state,
                PassEventKind kind) noexcept
    {
        if (state.AttackerSlot < 0 || state.DefenderSlot < 0)
        {
            return;
        }
        const auto& attacker =
            frame.Source.Cars[static_cast<std::size_t>(state.AttackerSlot)];
        const auto& defender =
            frame.Source.Cars[static_cast<std::size_t>(state.DefenderSlot)];
        PassEvent event;
        event.Kind = kind;
        event.AttackerSlot = state.AttackerSlot;
        event.DefenderSlot = state.DefenderSlot;
        event.AttackerActor = state.AttackerActor;
        event.DefenderActor = state.DefenderActor;
        event.Frame = frame.Source.Cars.front().Identity.Frame;
        event.ClockSeconds = frame.Source.PhysicsClockSeconds;
        event.AttemptDurationSeconds = std::max(0.0,
            frame.Source.PhysicsClockSeconds - state.AttemptBeganSeconds);
        event.SideBySideDurationSeconds = state.SideBySideAccumulatedSeconds;
        event.ClosestCenterDistanceCm = state.ClosestCenterDistanceCm;
        event.MaximumClosingSpeedCmS = state.MaximumClosingSpeedCmS;
        event.FinalForwardClearanceCm =
            attacker.TrackDistanceCm - defender.TrackDistanceCm;
        event.AttackerProgressDeltaCm =
            attacker.TrackDistanceCm - state.StartAttackerProgressCm;
        event.DefenderProgressDeltaCm =
            defender.TrackDistanceCm - state.StartDefenderProgressCm;
        event.Valid = pair.Valid && event.AttackerActor != 0 &&
            event.DefenderActor != 0 && event.AttackerActor != event.DefenderActor &&
            event.Frame != 0 && Finite(event.ClockSeconds) &&
            Finite(event.AttemptDurationSeconds) &&
            Finite(event.SideBySideDurationSeconds) &&
            Finite(event.ClosestCenterDistanceCm) &&
            Finite(event.MaximumClosingSpeedCmS) &&
            Finite(event.FinalForwardClearanceCm) &&
            Finite(event.AttackerProgressDeltaCm) &&
            Finite(event.DefenderProgressDeltaCm) &&
            !event.ObserverChangedThrottle && !event.ObserverChangedBrake &&
            !event.ObserverChangedSteering && !event.OfficialPositionAwarded;
        if (!event.Valid)
        {
            return;
        }
        Events[Next] = event;
        Next = (Next + 1) % PassEventCapacity;
        Count = std::min(Count + 1, PassEventCapacity);
    }

    void ClearAttempts() noexcept
    {
        States = {};
    }

    PassSettings Settings{};
    TelemetrySettings Telemetry{};
    std::array<PassPairState, PairCount> States{};
    std::array<PassEvent, PassEventCapacity> Events{};
    std::size_t Count = 0;
    std::size_t Next = 0;
    ReviewedFrame Previous{};
    bool HasFrame = false;
    PassSummary Summary{};
    double CompletedDurationTotal = 0.0;
};

} // namespace latebrake::racecraft::telemetry
