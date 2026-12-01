#pragma once

#include "Controls/ControlActionRouter.h"
#include "Controls/ControlActionState.h"
#include "Controls/ControlAuditReceipt.h"
#include "Controls/ControlEventDeduplication.h"
#include "Controls/ControlInputArbitration.h"
#include "Controls/ControlInputRecovery.h"
#include "Controls/ControlProfileBackup.h"
#include "Controls/ControlSafetyPolicy.h"
#include "Controls/ControlStateSnapshot.h"
#include "Controls/ControlTelemetrySummary.h"
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
struct ControlSystemPolicy final
{
    DeviceSessionPolicy Devices{};
    ActionStatePolicy Actions{};
    RecoveryPolicy Recovery{};
    ControlSafetyPolicy Safety{};
    ArbitrationPolicy Arbitration{};
    bool JournalInputs = true;
    bool TraceDrivingState = true;
    bool RecordLatency = true;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Devices.Valid() && Actions.Valid() && Recovery.Valid() &&
               Safety.Valid() && Arbitration.Valid();
    }
};

struct ControlProcessResult final
{
    std::size_t Routed = 0;
    std::size_t Applied = 0;
    std::size_t Rejected = 0;
    std::size_t ContextRejected = 0;
    bool Duplicate = false;
    bool DeviceAccepted = false;
    bool Valid = false;
};

struct DrivingControlFrame final
{
    double Steering = 0.0;
    double Throttle = 0.0;
    double Brake = 0.0;
    DeviceId ActiveDevice{};
    bool AssistanceActive = false;
    bool SafetyLimited = false;
    bool DrivingAllowed = false;
    bool IssuesEngineCommand = false;
    bool AwardsRaceProgress = false;
    bool Valid = false;
};

class ControlSystem final
{
public:
    [[nodiscard]] bool Configure(PersistedControlProfile profile,
                                 ControlSystemPolicy policy = {}) noexcept
    {
        if (!profile.Valid() || !policy.Valid()) return false;
        const auto diagnostics = DiagnoseControls(profile);
        if (!diagnostics.Valid || diagnostics.Blocking > 0 || diagnostics.Errors > 0) return false;
        Policy_ = policy;
        Profile_ = std::move(profile);
        if (!Devices_.Configure(policy.Devices)) return false;
        if (!Actions_.Configure(policy.Actions)) return false;
        if (!Recovery_.Configure(policy.Recovery)) return false;
        if (!Arbitrator_.Configure(policy.Arbitration)) return false;
        Router_.SetMappingTable(StandardDeviceMappings());
        Focus_.Reset();
        Dedup_.Reset();
        Journal_.Reset();
        Latency_.Reset();
        Trace_.Reset();
        Backups_.Reset();
        Context_ = BuildContextPolicy(ControlContext::Loading, false, true);
        LastFocusedContext_ = ControlContext::Loading;
        LastClock_ = 0.0;
        Configured_ = true;
        return true;
    }

    [[nodiscard]] bool ConnectDevice(DeviceId id, double clockSeconds,
                                     bool primary = false) noexcept
    {
        if (!Configured_) return false;
        return Devices_.Connect(id, clockSeconds, primary);
    }

    [[nodiscard]] bool DisconnectDevice(DeviceId id, double clockSeconds) noexcept
    {
        if (!Configured_) return false;
        const bool disconnected = Devices_.Disconnect(id, clockSeconds);
        if (disconnected && Devices_.Active() == DeviceId{})
            Actions_.ClearDriving();
        return disconnected;
    }

    [[nodiscard]] bool SetContext(ControlContext context, bool raceGreen,
                                  double clockSeconds) noexcept
    {
        if (!Configured_ || !Finite(clockSeconds) || clockSeconds < LastClock_) return false;
        LastClock_ = clockSeconds;
        const auto transition = ReviewContextTransition(Context_.Context, context, Focus_.State().Focused);
        Context_ = BuildContextPolicy(context, raceGreen, Focus_.State().Focused);
        if (!Context_.Valid) return false;
        if (context != ControlContext::Unfocused) LastFocusedContext_ = context;
        if (transition.ClearDrivingInputs) Actions_.ClearDriving();
        if (context == ControlContext::PauseMenu || context == ControlContext::Garage ||
            context == ControlContext::Results)
            (void)Focus_.ObserveMenu(true, clockSeconds);
        else
            (void)Focus_.ObserveMenu(false, clockSeconds);
        return true;
    }

    [[nodiscard]] bool SetFocus(bool focused, double clockSeconds) noexcept
    {
        if (!Configured_ || !Finite(clockSeconds) || clockSeconds < LastClock_) return false;
        if (!focused && Context_.Context != ControlContext::Unfocused)
            LastFocusedContext_ = Context_.Context;
        if (!Focus_.ObserveFocus(focused, clockSeconds)) return false;
        LastClock_ = clockSeconds;
        const auto restoredContext = focused ? LastFocusedContext_ : ControlContext::Unfocused;
        Context_ = BuildContextPolicy(restoredContext, Context_.RaceGreen, focused);
        if (!Context_.Valid) return false;
        if (!focused) Actions_.ClearDriving();
        return true;
    }

    [[nodiscard]] ControlProcessResult Process(const InputSample& sample,
                                               double dispatchClockSeconds) noexcept
    {
        ControlProcessResult result;
        if (!Configured_ || !sample.Valid() || !Finite(dispatchClockSeconds) ||
            dispatchClockSeconds < sample.ClockSeconds || dispatchClockSeconds < LastClock_)
            return result;
        LastClock_ = dispatchClockSeconds;
        if (!Dedup_.Admit(sample))
        {
            result.Duplicate = true;
            result.Valid = true;
            return result;
        }
        result.DeviceAccepted = Devices_.Observe(sample, Context_.MenuOpen);
        if (!result.DeviceAccepted)
        {
            ++result.Rejected;
            result.Valid = true;
            return result;
        }

        const auto batch = Router_.Route(Profile_.Bindings, sample, Context_);
        if (!batch.Valid) return result;
        result.Routed = batch.Count;
        result.ContextRejected = batch.ContextRejected;
        for (std::size_t i = 0; i < batch.Count; ++i)
        {
            const auto& routed = batch.Outputs[i];
            if (!routed.Valid) continue;
            ActionSignal signal = routed.Signal;
            signal.Value = CalibrateSignal(signal, routed.Source.Control, routed.Source.Value);
            if (!Actions_.Apply(signal, Context_))
            {
                ++result.Rejected;
                continue;
            }
            Recovery_.ObserveActivity(signal.Action, signal.ClockSeconds);
            ++result.Applied;
            if (Policy_.JournalInputs)
            {
                JournalEntry entry;
                entry.Sample = routed.Source;
                entry.Action = signal.Action;
                entry.OutputValue = signal.Value;
                entry.Reason = signal.Reason;
                entry.Accepted = true;
                entry.Consumed = signal.Consumed;
                (void)Journal_.Append(entry);
            }
        }
        if (Policy_.RecordLatency)
        {
            LatencySample latency;
            latency.Device = sample.Device;
            latency.Action = batch.Count > 0 ? batch.Outputs[0].Signal.Action : ControlAction::None;
            latency.Sequence = sample.Sequence;
            latency.InputClockSeconds = sample.ClockSeconds;
            latency.DispatchClockSeconds = dispatchClockSeconds;
            if (latency.Action != ControlAction::None) (void)Latency_.Observe(latency);
        }
        result.Rejected += batch.Unbound + batch.Invalid;
        result.Valid = true;
        return result;
    }

    [[nodiscard]] DrivingControlFrame BuildDrivingFrame(double clockSeconds,
                                                        bool grounded,
                                                        double speedCmS,
                                                        double yawRateRadS,
                                                        double lateralSlip) noexcept
    {
        DrivingControlFrame frame;
        if (!Configured_ || !Finite(clockSeconds) || clockSeconds < LastClock_) return frame;
        LastClock_ = clockSeconds;
        Actions_.Advance(clockSeconds);
        const bool activeConnected = Devices_.Active().Valid() &&
            Devices_.Find(Devices_.Active()) &&
            Devices_.Find(Devices_.Active())->State == DeviceConnectionState::Connected;
        const auto recovery = Recovery_.Review(Actions_, clockSeconds,
            Focus_.State().Focused, activeConnected);
        if (recovery.Valid && recovery.ClearDriving) Actions_.ClearDriving();

        DriverControlIntent intent;
        intent.Steering = Actions_.Value(ControlAction::Steer);
        intent.Throttle = Actions_.Value(ControlAction::Throttle);
        intent.Brake = Actions_.Value(ControlAction::Brake);
        intent.SpeedCmS = speedCmS;
        intent.YawRateRadS = yawRateRadS;
        intent.LateralSlip = lateralSlip;
        intent.Grounded = grounded;
        intent.RaceGreen = Context_.RaceGreen;
        intent.Valid = Finite(speedCmS) && Finite(yawRateRadS) && Finite(lateralSlip);
        const auto assisted = ApplyAccessibilityAssist(intent, Profile_.Accessibility);
        if (!assisted.Valid) return frame;

        ControlSafetyInput safetyInput;
        safetyInput.Steering = assisted.Steering;
        safetyInput.Throttle = assisted.Throttle;
        safetyInput.Brake = assisted.Brake;
        safetyInput.Grounded = grounded;
        safetyInput.Focused = Focus_.State().Focused;
        safetyInput.ContextAllowsDriving = Context_.AllowDrivingLayer && Focus_.State().DrivingAllowed;
        safetyInput.NeutralWitnessRequired = Focus_.State().ResumeRequiresNeutral || Recovery_.NeutralRequired();
        safetyInput.Valid = true;
        const auto safe = ApplyControlSafety(safetyInput, Policy_.Safety);
        if (!safe.Valid) return frame;
        if (safetyInput.NeutralWitnessRequired && !safe.NeutralSuppressed)
        {
            (void)Focus_.ObserveNeutral(safe.Steering, safe.Throttle, safe.Brake, clockSeconds);
            Recovery_.ClearNeutralRequirement();
        }

        frame.Steering = safe.Steering;
        frame.Throttle = safe.Throttle;
        frame.Brake = safe.Brake;
        frame.ActiveDevice = Devices_.Active();
        frame.AssistanceActive = assisted.AssistanceActive;
        frame.SafetyLimited = safe.FocusSuppressed || safe.ContextSuppressed ||
                              safe.NeutralSuppressed || safe.BrakeDominated || safe.AirborneLimited ||
                              safe.PedalClamped;
        frame.DrivingAllowed = safetyInput.ContextAllowsDriving && !safe.FocusSuppressed &&
                               !safe.ContextSuppressed && !safe.NeutralSuppressed;
        frame.IssuesEngineCommand = false;
        frame.AwardsRaceProgress = false;
        frame.Valid = true;

        if (Policy_.TraceDrivingState)
        {
            ControlTraceFrame trace;
            trace.ClockSeconds = clockSeconds;
            trace.Steering = frame.Steering;
            trace.Throttle = frame.Throttle;
            trace.Brake = frame.Brake;
            trace.ActiveDevice = frame.ActiveDevice;
            trace.Focused = Focus_.State().Focused;
            trace.MenuOpen = Context_.MenuOpen;
            trace.DrivingAllowed = frame.DrivingAllowed;
            trace.ProfileRevision = Profile_.ContentRevision;
            (void)Trace_.Append(trace);
        }
        return frame;
    }

    [[nodiscard]] bool ReplaceProfile(PersistedControlProfile profile,
                                      double clockSeconds) noexcept
    {
        if (!Configured_ || !profile.Valid() || !Finite(clockSeconds) || clockSeconds < LastClock_) return false;
        const auto diagnostics = DiagnoseControls(profile);
        if (!diagnostics.Ready()) return false;
        if (!Backups_.Capture(Profile_, clockSeconds)) return false;
        Profile_ = std::move(profile);
        Actions_.ClearDriving();
        LastClock_ = clockSeconds;
        return true;
    }

    [[nodiscard]] ControlTelemetrySummary Telemetry() const noexcept
    {
        const auto latency = Latency_.Review();
        return BuildTelemetrySummary(Journal_, Trace_, latency, Profile_.ContentRevision);
    }

    [[nodiscard]] ControlReadinessReport Readiness(ReadinessEvidence evidence) const noexcept
    {
        const auto telemetry = Telemetry();
        const ReliabilityReport* reliability = telemetry.Reliability.Valid ? &telemetry.Reliability : nullptr;
        return ReviewControlReadiness(Profile_, evidence, reliability);
    }

    [[nodiscard]] ControlAuditReceipt Audit(ReadinessEvidence evidence) const noexcept
    {
        const auto readiness = Readiness(evidence);
        return BuildAuditReceipt(Profile_, readiness);
    }

    [[nodiscard]] ControlStateSnapshot Snapshot(double clockSeconds) const noexcept
    {
        return CaptureControlState(Actions_, Devices_, Focus_.State(), clockSeconds);
    }

    [[nodiscard]] const PersistedControlProfile& Profile() const noexcept { return Profile_; }
    [[nodiscard]] const DeviceSession& Devices() const noexcept { return Devices_; }
    [[nodiscard]] const ActionStateTable& Actions() const noexcept { return Actions_; }
    [[nodiscard]] const InputJournal& Journal() const noexcept { return Journal_; }
    [[nodiscard]] const ControlSessionTrace& Trace() const noexcept { return Trace_; }
    [[nodiscard]] bool Configured() const noexcept { return Configured_; }

private:
    [[nodiscard]] double CalibrateSignal(const ActionSignal& signal,
                                         const PhysicalControl& control,
                                         double raw) const noexcept
    {
        if (!control.IsAxis()) return signal.Value;
        if (control.Device != DeviceKind::Gamepad) return signal.Value;
        if (signal.Action == ControlAction::Steer)
            return EvaluateAxis(raw, Profile_.GamepadAxes.Steering,
                                Profile_.GamepadAxes.SteeringCurve).Curved;
        if (signal.Action == ControlAction::Throttle)
            return EvaluateAxis(raw, Profile_.GamepadAxes.Throttle,
                                Profile_.GamepadAxes.ThrottleCurve).Curved;
        if (signal.Action == ControlAction::Brake)
            return EvaluateAxis(raw, Profile_.GamepadAxes.Brake,
                                Profile_.GamepadAxes.BrakeCurve).Curved;
        return signal.Value;
    }

    ControlSystemPolicy Policy_{};
    PersistedControlProfile Profile_{};
    DeviceSession Devices_{};
    ActionRouter Router_{};
    ActionStateTable Actions_{};
    InputArbitrator Arbitrator_{};
    FocusSafetyGuard Focus_{};
    InputRecoveryGuard Recovery_{};
    EventDeduplicator Dedup_{};
    InputJournal Journal_{};
    LatencyAnalyzer Latency_{};
    ControlSessionTrace Trace_{};
    ProfileBackupRing Backups_{};
    ContextPolicy Context_{};
    ControlContext LastFocusedContext_ = ControlContext::Loading;
    double LastClock_ = 0.0;
    bool Configured_ = false;
};

} // namespace latebrake::controls
