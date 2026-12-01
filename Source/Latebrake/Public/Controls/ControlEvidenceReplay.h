#pragma once

#include "Controls/ControlActionState.h"
#include "Controls/ControlSessionEvidence.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
struct EvidenceReplayPolicy final
{
    ActionStatePolicy Actions{};
    ControlContext Context = ControlContext::Driving;
    bool RaceGreen = true;
    bool Focused = true;
    bool StopOnContextRejection = false;
    bool RequireAcceptedEvidence = false;
    bool RequireReadOnlyArchive = true;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Actions.Valid() && Context != ControlContext::Unfocused;
    }
};

struct EvidenceActionReplay final
{
    ControlAction Action = ControlAction::None;
    double FinalValue = 0.0;
    double MaximumAbsoluteValue = 0.0;
    std::uint64_t Applied = 0;
    std::uint64_t Rejected = 0;
    std::uint64_t Presses = 0;
    std::uint64_t Releases = 0;
    std::uint64_t Toggles = 0;
    bool FinalHeld = false;
    bool FinalToggled = false;
    bool Valid = false;
};

struct ControlEvidenceReplayReview final
{
    std::array<EvidenceActionReplay, static_cast<std::size_t>(ControlAction::Count)> Actions{};
    std::size_t SourceRecords = 0;
    std::size_t AppliedRecords = 0;
    std::size_t ContextRejected = 0;
    std::size_t EvidenceRejected = 0;
    std::size_t AcceptedSourceRecords = 0;
    std::size_t RejectedSourceRecords = 0;
    std::uint64_t FirstSequence = 0;
    std::uint64_t LastSequence = 0;
    std::uint64_t ReplayHash = 0;
    double FirstClockSeconds = 0.0;
    double LastClockSeconds = 0.0;
    double DurationSeconds = 0.0;
    bool SourceVerified = false;
    bool ReadOnly = false;
    bool IssuesEngineCommand = false;
    bool AwardsRaceProgress = false;
    bool Valid = false;
};

inline std::uint64_t MixEvidenceReplayHash(std::uint64_t hash,
                                           const ControlEvidenceRecord& record,
                                           bool applied) noexcept
{
    hash = MixControlEvidence(hash, record.RecordHash);
    hash = MixControlEvidence(hash, static_cast<std::uint64_t>(record.Action));
    hash = MixControlEvidence(hash, EvidenceDoubleBits(record.OutputValue));
    hash = MixControlEvidence(hash, applied ? 1u : 0u);
    return hash;
}

class ControlEvidenceStateReplayer final
{
public:
    [[nodiscard]] bool Configure(EvidenceReplayPolicy policy) noexcept
    {
        if (!policy.Valid()) return false;
        Policy_ = policy;
        Configured_ = States_.Configure(policy.Actions);
        Review_ = {};
        return Configured_;
    }

    void Reset() noexcept
    {
        if (Configured_) States_.Reset();
        Review_ = {};
    }

    [[nodiscard]] ControlEvidenceReplayReview Replay(const ControlEvidenceArchive& archive) noexcept
    {
        Reset();
        if (!Configured_ || !Policy_.Valid() || !archive.Verify()) return Review_;
        if (Policy_.RequireReadOnlyArchive && !EvidenceSafeToPersist(archive)) return Review_;
        const auto context = BuildContextPolicy(Policy_.Context, Policy_.RaceGreen, Policy_.Focused);
        if (!context.Valid) return Review_;
        std::uint64_t replayHash = 0x4c425f5245504c59ull;
        for (std::size_t i = 0; i < archive.Size(); ++i)
        {
            const auto* record = archive.At(i);
            if (!record || !record->SafeObserverRecord())
            {
                ++Review_.EvidenceRejected;
                if (Policy_.StopOnContextRejection) return {};
                continue;
            }
            ++Review_.SourceRecords;
            if (record->Accepted) ++Review_.AcceptedSourceRecords;
            else ++Review_.RejectedSourceRecords;
            if (Policy_.RequireAcceptedEvidence && !record->Accepted)
            {
                ++Review_.EvidenceRejected;
                replayHash = MixEvidenceReplayHash(replayHash, *record, false);
                continue;
            }
            if (Review_.FirstSequence == 0)
            {
                Review_.FirstSequence = record->Sequence;
                Review_.FirstClockSeconds = record->InputClockSeconds;
            }
            Review_.LastSequence = record->Sequence;
            Review_.LastClockSeconds = record->InputClockSeconds;

            ActionSignal signal;
            signal.Action = record->Action;
            signal.Device = record->Device;
            signal.Edge = record->Edge;
            signal.Value = record->OutputValue;
            signal.ClockSeconds = record->InputClockSeconds;
            signal.Reason = record->Reason;
            signal.Consumed = record->Consumed;
            signal.Valid = true;
            const bool applied = States_.Apply(signal, context);
            replayHash = MixEvidenceReplayHash(replayHash, *record, applied);
            auto& action = Review_.Actions[static_cast<std::size_t>(record->Action)];
            action.Action = record->Action;
            if (!applied)
            {
                ++action.Rejected;
                ++Review_.ContextRejected;
                action.Valid = true;
                if (Policy_.StopOnContextRejection) return {};
                continue;
            }
            ++Review_.AppliedRecords;
            ++action.Applied;
            const auto* state = States_.Get(record->Action);
            if (!state || !state->Valid) return {};
            action.FinalValue = state->Value;
            action.MaximumAbsoluteValue = std::max(action.MaximumAbsoluteValue,
                                                   std::abs(state->Value));
            action.Presses += state->Pressed ? 1u : 0u;
            action.Releases += state->Released ? 1u : 0u;
            action.Toggles += state->Pressed && StatesToggle(record->Action) ? 1u : 0u;
            action.FinalHeld = state->Held;
            action.FinalToggled = state->Toggled;
            action.Valid = true;
        }
        if (Review_.SourceRecords == 0) return Review_;
        Review_.DurationSeconds = Review_.LastClockSeconds - Review_.FirstClockSeconds;
        Review_.ReplayHash = replayHash;
        Review_.SourceVerified = archive.Verify();
        Review_.ReadOnly = archive.Header().ReadOnlyEvidence &&
                           !archive.Header().ContainsPersonalText &&
                           !archive.Header().ContainsNetworkIdentity;
        Review_.IssuesEngineCommand = false;
        Review_.AwardsRaceProgress = false;
        Review_.Valid = Review_.SourceVerified && Review_.ReadOnly &&
                        !Review_.IssuesEngineCommand && !Review_.AwardsRaceProgress &&
                        Finite(Review_.DurationSeconds) && Review_.DurationSeconds >= 0.0 &&
                        Review_.AppliedRecords + Review_.ContextRejected + Review_.EvidenceRejected >=
                            Review_.SourceRecords;
        return Review_;
    }

    [[nodiscard]] const ActionStateTable& States() const noexcept { return States_; }
    [[nodiscard]] const ControlEvidenceReplayReview& Review() const noexcept { return Review_; }

private:
    [[nodiscard]] bool StatesToggle(ControlAction action) const noexcept
    {
        if (action == ControlAction::Pause) return Policy_.Actions.TogglePause;
        if (action == ControlAction::TelemetryToggle) return Policy_.Actions.ToggleTelemetry;
        if (action == ControlAction::LookBack) return Policy_.Actions.ToggleLookBack;
        return false;
    }

    EvidenceReplayPolicy Policy_{};
    ActionStateTable States_{};
    ControlEvidenceReplayReview Review_{};
    bool Configured_ = false;
};

inline bool EquivalentReplay(const ControlEvidenceReplayReview& first,
                             const ControlEvidenceReplayReview& second,
                             double tolerance = 1.0e-9) noexcept
{
    if (!first.Valid || !second.Valid || first.ReplayHash != second.ReplayHash ||
        first.SourceRecords != second.SourceRecords ||
        first.AppliedRecords != second.AppliedRecords ||
        first.ContextRejected != second.ContextRejected ||
        first.EvidenceRejected != second.EvidenceRejected ||
        first.IssuesEngineCommand != second.IssuesEngineCommand ||
        first.AwardsRaceProgress != second.AwardsRaceProgress)
        return false;
    for (std::size_t i = 1; i < first.Actions.size(); ++i)
    {
        const auto& a = first.Actions[i];
        const auto& b = second.Actions[i];
        if (a.Valid != b.Valid) return false;
        if (!a.Valid) continue;
        if (a.Action != b.Action || a.Applied != b.Applied || a.Rejected != b.Rejected ||
            a.Presses != b.Presses || a.Releases != b.Releases || a.Toggles != b.Toggles ||
            a.FinalHeld != b.FinalHeld || a.FinalToggled != b.FinalToggled ||
            !Approx(a.FinalValue, b.FinalValue, tolerance) ||
            !Approx(a.MaximumAbsoluteValue, b.MaximumAbsoluteValue, tolerance))
            return false;
    }
    return true;
}

} // namespace latebrake::controls
