#pragma once

#include "Accessibility/AccessibilityPreferences.h"
#include "Accessibility/AssistedInputPolicy.h"
#include "Accessibility/ControlProfile.h"
#include "Accessibility/Diagnostics.h"
#include "Accessibility/ProfileHistory.h"
#include "Accessibility/RuntimeResolver.h"
#include "Accessibility/SessionAudit.h"

#include <cmath>
#include <cstdint>

namespace latebrake::accessibility
{
struct AccessibilityFrameInput final
{
    double timestampSeconds = 0.0;
    double deltaSeconds = 0.0;
    AssistanceObservation assistance{};
    double engineHapticDemand = 0.0;
    double roadHapticDemand = 0.0;
    double impactHapticDemand = 0.0;
    bool raceActive = false;
    bool playerControl = true;

    bool Valid() const noexcept
    {
        return std::isfinite(timestampSeconds) &&
               timestampSeconds >= 0.0 &&
               std::isfinite(deltaSeconds) &&
               deltaSeconds >= 0.0 &&
               deltaSeconds <= 1.0;
    }
};

struct AccessibilityFrameOutput final
{
    DriverCommand rawCommand{};
    DriverCommand command{};
    AssistanceResult assistance{};
    HapticOutput haptics{};
    MotionComfortOutput motion{};
    ReadabilityOutput readability{};
    bool valid = false;
};

class AccessibilityRuntime final
{
public:
    bool Initialize(const ControlProfile& profile, double nowSeconds)
    {
        if (!std::isfinite(nowSeconds) ||
            nowSeconds < 0.0 ||
            !history_.Reset(profile) ||
            !resolver_.BindProfile(profile))
        {
            audit_.Record({
                AuditEventKind::ProfileRejected,
                std::isfinite(nowSeconds) && nowSeconds >= 0.0 ? nowSeconds : 0.0,
                profile.revision,
            });
            return false;
        }
        profile_ = profile;
        audit_.Reset();
        audit_.Record({
            AuditEventKind::ProfileActivated,
            nowSeconds,
            profile.revision,
        });
        initialized_ = true;
        focus_ = true;
        return true;
    }

    bool ApplyProfile(const ControlProfile& profile, double nowSeconds)
    {
        if (!initialized_ ||
            !std::isfinite(nowSeconds) ||
            nowSeconds < 0.0 ||
            !CanActivateProfile(profile))
        {
            audit_.Record({
                AuditEventKind::ProfileRejected,
                std::isfinite(nowSeconds) && nowSeconds >= 0.0 ? nowSeconds : 0.0,
                profile.revision,
            });
            return false;
        }
        if (!history_.Commit(profile) ||
            !resolver_.BindProfile(profile))
        {
            audit_.Record({
                AuditEventKind::ProfileRejected,
                nowSeconds,
                profile.revision,
            });
            return false;
        }
        profile_ = profile;
        audit_.Record({
            AuditEventKind::ProfileActivated,
            nowSeconds,
            profile.revision,
        });
        return true;
    }

    bool UndoProfile(double nowSeconds)
    {
        if (!initialized_ ||
            !std::isfinite(nowSeconds) ||
            nowSeconds < 0.0 ||
            !history_.Undo())
        {
            return false;
        }
        const auto* current = history_.Current();
        if (!current || !resolver_.BindProfile(*current))
        {
            return false;
        }
        profile_ = *current;
        audit_.Record({
            AuditEventKind::ProfileActivated,
            nowSeconds,
            profile_.revision,
        });
        return true;
    }

    bool RedoProfile(double nowSeconds)
    {
        if (!initialized_ ||
            !std::isfinite(nowSeconds) ||
            nowSeconds < 0.0 ||
            !history_.Redo())
        {
            return false;
        }
        const auto* current = history_.Current();
        if (!current || !resolver_.BindProfile(*current))
        {
            return false;
        }
        profile_ = *current;
        audit_.Record({
            AuditEventKind::ProfileActivated,
            nowSeconds,
            profile_.revision,
        });
        return true;
    }

    bool ObserveSignal(const RawSignal& signal) noexcept
    {
        if (!initialized_ || !focus_)
        {
            return false;
        }
        const auto before = resolver_.Devices().SelectedToken();
        const bool matched = resolver_.Observe(signal);
        const auto after = resolver_.Devices().SelectedToken();
        if (after != 0 && after != before)
        {
            audit_.Record({
                AuditEventKind::DeviceSelected,
                signal.timestampSeconds,
                profile_.revision,
                after,
                resolver_.Devices().SelectedKind(),
            });
        }
        return matched;
    }

    void DisconnectDevice(
        std::uint64_t token,
        InputDeviceKind kind,
        double nowSeconds) noexcept
    {
        if (!initialized_)
        {
            return;
        }
        resolver_.DisconnectDevice(token, kind, nowSeconds);
        audit_.Record({
            AuditEventKind::DeviceDisconnected,
            nowSeconds,
            profile_.revision,
            token,
            kind,
        });
    }

    void SetFocus(bool focus, double nowSeconds) noexcept
    {
        if (!initialized_ ||
            focus_ == focus ||
            !std::isfinite(nowSeconds) ||
            nowSeconds < 0.0)
        {
            return;
        }
        focus_ = focus;
        resolver_.SetFocus(focus);
        audit_.Record({
            focus ? AuditEventKind::FocusGained : AuditEventKind::FocusLost,
            nowSeconds,
            profile_.revision,
        });
    }

    void SetContext(BindingContext context) noexcept
    {
        resolver_.SetContext(context);
    }

    AccessibilityFrameOutput ResolveFrame(
        AccessibilityFrameInput frame) noexcept
    {
        AccessibilityFrameOutput output;
        if (!initialized_ ||
            !focus_ ||
            !frame.Valid())
        {
            return output;
        }
        output.rawCommand = resolver_.DriverCommandFromActions();
        frame.assistance.raceActive = frame.raceActive;
        frame.assistance.playerControl = frame.playerControl;
        output.assistance = ApplyAssistance(
            output.rawCommand,
            frame.assistance,
            profile_.assists);
        output.command = output.assistance.qualified
            ? output.assistance.command
            : output.rawCommand;
        output.haptics = ResolveHaptics(
            profile_.haptics,
            frame.engineHapticDemand,
            frame.roadHapticDemand,
            frame.impactHapticDemand);
        output.motion = ResolveMotionComfort(profile_.motion);
        output.readability = ResolveReadability(profile_.readability);
        output.valid =
            output.command.Finite() &&
            output.motion.valid &&
            output.readability.valid;
        if (output.assistance.qualified &&
            (output.assistance.steeringApplied ||
             output.assistance.throttleApplied ||
             output.assistance.brakingApplied))
        {
            audit_.Record({
                AuditEventKind::AssistanceApplied,
                frame.timestampSeconds,
                profile_.revision,
            });
        }
        else if (!output.assistance.qualified &&
                 (profile_.assists.steering != AssistMode::Off ||
                  profile_.assists.throttle != AssistMode::Off ||
                  profile_.assists.braking != AssistMode::Off))
        {
            audit_.Record({
                AuditEventKind::AssistanceRejected,
                frame.timestampSeconds,
                profile_.revision,
            });
        }
        return output;
    }

    bool Initialized() const noexcept { return initialized_; }
    bool HasFocus() const noexcept { return focus_; }
    const ControlProfile& Profile() const noexcept { return profile_; }
    const ControlRuntimeResolver& Resolver() const noexcept { return resolver_; }
    const ControlSessionAudit& Audit() const noexcept { return audit_; }
    DiagnosticReport Diagnostics() const noexcept
    {
        return DiagnoseProfile(profile_, &resolver_.Devices());
    }

private:
    ControlProfile profile_{};
    ProfileHistory history_{};
    ControlRuntimeResolver resolver_{};
    ControlSessionAudit audit_{};
    bool initialized_ = false;
    bool focus_ = true;
};
} // namespace latebrake::accessibility
