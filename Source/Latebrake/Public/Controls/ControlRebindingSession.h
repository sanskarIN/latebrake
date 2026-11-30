#pragma once

#include "Controls/ControlConflictResolver.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace latebrake::controls
{
enum class RebindState : std::uint8_t
{
    Idle,
    Capturing,
    AwaitingConflictDecision,
    Previewing,
    Committed,
    Cancelled,
    Failed
};

enum class CaptureFault : std::uint8_t
{
    None,
    InvalidSample,
    UnsupportedControl,
    ReservedControl,
    NoiseBelowThreshold,
    WrongDevice,
    Timeout,
    Conflict,
    ProfileInvalid
};

struct RebindRequest final
{
    ControlAction Action = ControlAction::None;
    BindingLayer Layer = BindingLayer::Driving;
    AxisSemantic Axis = AxisSemantic::None;
    DeviceKind RequiredDevice = DeviceKind::Unknown;
    double AnalogCaptureThreshold = 0.55;
    double TimeoutSeconds = 10.0;
    bool Primary = true;
    bool ConsumesInput = true;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Action != ControlAction::None && Action < ControlAction::Count &&
               Finite(AnalogCaptureThreshold) && AnalogCaptureThreshold >= 0.1 &&
               AnalogCaptureThreshold <= 1.0 && Finite(TimeoutSeconds) &&
               TimeoutSeconds >= 1.0 && TimeoutSeconds <= 60.0 &&
               (ActionIsAnalog(Action) ? Axis != AxisSemantic::None : Axis == AxisSemantic::None);
    }
};

struct RebindPreview final
{
    ActionBinding Candidate{};
    ConflictReport Conflicts{};
    ResolutionPlan Proposed{};
    CaptureFault Fault = CaptureFault::None;
    bool Valid = false;
};

class RebindingSession final
{
public:
    [[nodiscard]] bool Begin(const ControlBindingProfile& source,
                             RebindRequest request,
                             double clockSeconds) noexcept
    {
        if (!request.Valid() || !Finite(clockSeconds) || clockSeconds < 0.0)
        {
            Fail(CaptureFault::ProfileInvalid);
            return false;
        }
        const auto audit = source.Audit();
        if (!audit.Valid)
        {
            Fail(CaptureFault::ProfileInvalid);
            return false;
        }
        Working_ = source;
        Original_ = source;
        Request_ = request;
        StartClock_ = clockSeconds;
        LastClock_ = clockSeconds;
        Captured_ = {};
        Preview_ = {};
        State_ = RebindState::Capturing;
        Fault_ = CaptureFault::None;
        ++SessionId_;
        return true;
    }

    void Cancel() noexcept
    {
        if (State_ == RebindState::Idle || State_ == RebindState::Committed) return;
        Working_ = Original_;
        State_ = RebindState::Cancelled;
        Fault_ = CaptureFault::None;
        Captured_ = {};
        Preview_ = {};
    }

    [[nodiscard]] RebindState State() const noexcept { return State_; }
    [[nodiscard]] CaptureFault Fault() const noexcept { return Fault_; }
    [[nodiscard]] std::uint64_t SessionId() const noexcept { return SessionId_; }
    [[nodiscard]] const ControlBindingProfile& Working() const noexcept { return Working_; }
    [[nodiscard]] const ControlBindingProfile& Original() const noexcept { return Original_; }
    [[nodiscard]] const RebindPreview& Preview() const noexcept { return Preview_; }

    [[nodiscard]] bool Observe(const InputSample& sample) noexcept
    {
        if (State_ != RebindState::Capturing || !sample.Valid())
        {
            if (State_ == RebindState::Capturing) Fail(CaptureFault::InvalidSample);
            return false;
        }
        if (sample.ClockSeconds < LastClock_)
        {
            Fail(CaptureFault::InvalidSample);
            return false;
        }
        LastClock_ = sample.ClockSeconds;
        if (sample.ClockSeconds - StartClock_ > Request_.TimeoutSeconds)
        {
            Fail(CaptureFault::Timeout);
            return false;
        }
        if (!sample.ApplicationFocused) return false;
        if (Request_.RequiredDevice != DeviceKind::Unknown &&
            sample.Control.Device != Request_.RequiredDevice)
        {
            Fault_ = CaptureFault::WrongDevice;
            return false;
        }
        if (ReservedSystemControl(sample.Control))
        {
            Fault_ = CaptureFault::ReservedControl;
            return false;
        }
        if (sample.Control.IsAxis())
        {
            if (!ActionIsAnalog(Request_.Action))
            {
                Fault_ = CaptureFault::UnsupportedControl;
                return false;
            }
            if (sample.Edge != InputEdge::Analog ||
                std::abs(sample.Value) < Request_.AnalogCaptureThreshold)
            {
                Fault_ = CaptureFault::NoiseBelowThreshold;
                return false;
            }
        }
        else if (sample.Edge != InputEdge::Pressed)
        {
            return false;
        }

        Captured_.Action = Request_.Action;
        Captured_.Control = sample.Control;
        Captured_.Layer = Request_.Layer;
        Captured_.Axis = sample.Control.IsAxis() ? Request_.Axis : AxisSemantic::None;
        Captured_.Primary = Request_.Primary;
        Captured_.Enabled = true;
        Captured_.ConsumesInput = Request_.ConsumesInput;
        if (!Captured_.Valid())
        {
            Fail(CaptureFault::UnsupportedControl);
            return false;
        }
        BuildPreview(ConflictResolutionMode::Reject);
        return true;
    }

    [[nodiscard]] bool ChooseResolution(ConflictResolutionMode mode) noexcept
    {
        if (State_ != RebindState::AwaitingConflictDecision &&
            State_ != RebindState::Previewing) return false;
        BuildPreview(mode);
        if (!Preview_.Valid)
        {
            Fault_ = CaptureFault::Conflict;
            State_ = RebindState::AwaitingConflictDecision;
            return false;
        }
        State_ = RebindState::Previewing;
        Fault_ = CaptureFault::None;
        return true;
    }

    [[nodiscard]] bool Commit() noexcept
    {
        if (State_ != RebindState::Previewing || !Preview_.Valid) return false;
        ControlBindingProfile candidate = Original_;
        const auto outcome = ApplyCandidate(candidate, Captured_, Preview_.Proposed.Mode);
        if (!outcome.Valid || outcome.Disposition == RebindDisposition::RejectedConflict ||
            outcome.Disposition == RebindDisposition::RejectedInvalid ||
            outcome.Disposition == RebindDisposition::RejectedReserved)
        {
            Fail(CaptureFault::Conflict);
            return false;
        }
        Working_ = std::move(candidate);
        State_ = RebindState::Committed;
        Fault_ = CaptureFault::None;
        return true;
    }

    [[nodiscard]] bool Tick(double clockSeconds) noexcept
    {
        if (State_ != RebindState::Capturing) return true;
        if (!Finite(clockSeconds) || clockSeconds < LastClock_)
        {
            Fail(CaptureFault::InvalidSample);
            return false;
        }
        LastClock_ = clockSeconds;
        if (clockSeconds - StartClock_ > Request_.TimeoutSeconds)
        {
            Fail(CaptureFault::Timeout);
            return false;
        }
        return true;
    }

private:
    void BuildPreview(ConflictResolutionMode mode) noexcept
    {
        Preview_ = {};
        Preview_.Candidate = Captured_;
        ControlBindingProfile scratch = Original_;
        const auto plan = PlanResolution(scratch, Captured_, mode);
        Preview_.Proposed = plan;
        Preview_.Conflicts = AnalyzeConflicts(scratch);
        Preview_.Fault = CaptureFault::None;
        if (mode == ConflictResolutionMode::Reject && plan.AffectedCount > 0)
        {
            Preview_.Fault = CaptureFault::Conflict;
            State_ = RebindState::AwaitingConflictDecision;
            Fault_ = CaptureFault::Conflict;
            return;
        }
        Preview_.Valid = plan.Valid;
        State_ = plan.Valid ? RebindState::Previewing : RebindState::AwaitingConflictDecision;
        Fault_ = plan.Valid ? CaptureFault::None : CaptureFault::Conflict;
    }

    void Fail(CaptureFault fault) noexcept
    {
        Fault_ = fault;
        State_ = RebindState::Failed;
        Working_ = Original_;
        Captured_ = {};
        Preview_ = {};
    }

    ControlBindingProfile Original_{};
    ControlBindingProfile Working_{};
    RebindRequest Request_{};
    ActionBinding Captured_{};
    RebindPreview Preview_{};
    RebindState State_ = RebindState::Idle;
    CaptureFault Fault_ = CaptureFault::None;
    double StartClock_ = 0.0;
    double LastClock_ = 0.0;
    std::uint64_t SessionId_ = 0;
};

} // namespace latebrake::controls
