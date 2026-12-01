#pragma once

#include "Controls/ControlDiagnostics.h"
#include "Controls/ControlProfileDiff.h"
#include <cstdint>
#include <optional>

namespace latebrake::controls
{
enum class TransactionState : std::uint8_t
{
    Idle,
    Open,
    Previewed,
    Committed,
    RolledBack,
    Failed
};

enum class TransactionFault : std::uint8_t
{
    None,
    InvalidBase,
    RevisionMismatch,
    InvalidMutation,
    ValidationFailed,
    ConflictIntroduced,
    PersistenceFailed
};

struct TransactionPreview final
{
    ProfileDiff Diff{};
    DiagnosticReport Diagnostics{};
    std::uint64_t BaseRevision = 0;
    std::uint64_t CandidateRevision = 0;
    bool RequiresConfirmation = false;
    bool SafeToCommit = false;
    bool Valid = false;
};

class ControlProfileTransaction final
{
public:
    [[nodiscard]] bool Begin(const PersistedControlProfile& base) noexcept
    {
        if (!base.Valid())
        {
            State_ = TransactionState::Failed;
            Fault_ = TransactionFault::InvalidBase;
            return false;
        }
        Base_ = base;
        Working_ = base;
        BaseRevision_ = base.ContentRevision;
        State_ = TransactionState::Open;
        Fault_ = TransactionFault::None;
        Preview_ = {};
        return true;
    }

    [[nodiscard]] bool ReplaceBindings(ControlBindingProfile profile) noexcept
    {
        if (!CanMutate() || !profile.Audit().Valid) return Fail(TransactionFault::InvalidMutation);
        Working_.Bindings = std::move(profile);
        Touch();
        return true;
    }

    [[nodiscard]] bool SetAccessibility(AccessibilityOptions options) noexcept
    {
        if (!CanMutate()) return false;
        std::uint32_t clamped = 0;
        auto sanitized = SanitizeAccessibility(options, &clamped);
        if (!sanitized.Valid()) return Fail(TransactionFault::InvalidMutation);
        Working_.Accessibility = sanitized;
        Touch();
        return true;
    }

    [[nodiscard]] bool SetGamepadAxes(GamepadAxisProfile axes) noexcept
    {
        if (!CanMutate() || !axes.Valid()) return Fail(TransactionFault::InvalidMutation);
        Working_.GamepadAxes = axes;
        Touch();
        return true;
    }

    [[nodiscard]] bool SetKeyboard(KeyboardControlPolicy keyboard) noexcept
    {
        if (!CanMutate() || !keyboard.Valid()) return Fail(TransactionFault::InvalidMutation);
        Working_.Keyboard = keyboard;
        Touch();
        return true;
    }

    [[nodiscard]] bool SetRumble(RumbleComfortPolicy rumble) noexcept
    {
        if (!CanMutate() || !rumble.Valid()) return Fail(TransactionFault::InvalidMutation);
        Working_.Rumble = rumble;
        Touch();
        return true;
    }

    [[nodiscard]] bool Rename(std::string name)
    {
        if (!CanMutate() || name.empty() || name.size() > MaximumProfileNameBytes)
            return Fail(TransactionFault::InvalidMutation);
        Working_.Identity.Name = std::move(name);
        ++Working_.Identity.Revision;
        Touch();
        return true;
    }

    [[nodiscard]] TransactionPreview Preview() noexcept
    {
        Preview_ = {};
        if (!CanMutate() || !Working_.Valid())
        {
            Fault_ = TransactionFault::ValidationFailed;
            return Preview_;
        }
        const auto conflicts = AnalyzeConflicts(Working_.Bindings);
        if (!conflicts.Valid || conflicts.Blocking > 0)
        {
            Fault_ = TransactionFault::ConflictIntroduced;
            return Preview_;
        }
        Preview_.Diff = DiffProfiles(Base_, Working_);
        Preview_.Diagnostics = DiagnoseControls(Working_);
        Preview_.BaseRevision = BaseRevision_;
        Preview_.CandidateRevision = Working_.ContentRevision;
        Preview_.RequiresConfirmation = Preview_.Diff.HasBreakingChange ||
                                        Preview_.Diagnostics.Warnings > 0;
        Preview_.SafeToCommit = Preview_.Diff.Valid && Preview_.Diagnostics.Ready();
        Preview_.Valid = true;
        State_ = TransactionState::Previewed;
        Fault_ = TransactionFault::None;
        return Preview_;
    }

    [[nodiscard]] bool Commit(PersistedControlProfile& destination,
                              std::uint64_t expectedRevision) noexcept
    {
        if (State_ != TransactionState::Previewed || !Preview_.Valid || !Preview_.SafeToCommit)
            return Fail(TransactionFault::ValidationFailed);
        if (destination.ContentRevision != expectedRevision || expectedRevision != BaseRevision_)
            return Fail(TransactionFault::RevisionMismatch);
        const auto encoded = SerializeProfile(Working_);
        const auto decoded = ParseProfile(encoded);
        if (encoded.empty() || !decoded.Valid || SerializeProfile(decoded.Profile) != encoded)
            return Fail(TransactionFault::PersistenceFailed);
        destination = Working_;
        State_ = TransactionState::Committed;
        Fault_ = TransactionFault::None;
        return true;
    }

    void Rollback() noexcept
    {
        if (State_ == TransactionState::Committed || State_ == TransactionState::Idle) return;
        Working_ = Base_;
        State_ = TransactionState::RolledBack;
        Fault_ = TransactionFault::None;
        Preview_ = {};
    }

    [[nodiscard]] TransactionState State() const noexcept { return State_; }
    [[nodiscard]] TransactionFault Fault() const noexcept { return Fault_; }
    [[nodiscard]] const PersistedControlProfile& Working() const noexcept { return Working_; }
    [[nodiscard]] const PersistedControlProfile& Base() const noexcept { return Base_; }

private:
    [[nodiscard]] bool CanMutate() const noexcept
    {
        return State_ == TransactionState::Open || State_ == TransactionState::Previewed;
    }

    void Touch() noexcept
    {
        ++Working_.ContentRevision;
        ++Working_.Identity.Revision;
        State_ = TransactionState::Open;
        Preview_ = {};
    }

    bool Fail(TransactionFault fault) noexcept
    {
        Fault_ = fault;
        State_ = TransactionState::Failed;
        return false;
    }

    PersistedControlProfile Base_{};
    PersistedControlProfile Working_{};
    TransactionPreview Preview_{};
    TransactionState State_ = TransactionState::Idle;
    TransactionFault Fault_ = TransactionFault::None;
    std::uint64_t BaseRevision_ = 0;
};

} // namespace latebrake::controls
