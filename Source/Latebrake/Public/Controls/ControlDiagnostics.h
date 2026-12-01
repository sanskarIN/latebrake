#pragma once

#include "Controls/ControlConflictResolver.h"
#include "Controls/ControlDeviceHealth.h"
#include "Controls/ControlProfileShareCode.h"
#include "Controls/ControlSafeAreaReadability.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace latebrake::controls
{
enum class DiagnosticSeverity : std::uint8_t
{
    Info,
    Warning,
    Error,
    Blocking
};

enum class DiagnosticCode : std::uint16_t
{
    None,
    ProfileInvalid,
    BindingConflict,
    MissingDrivingAction,
    MissingMenuAction,
    ReservedBinding,
    GamepadCalibrationUnverified,
    CurveNonMonotonic,
    DeviceUnavailable,
    DeviceUnreliable,
    HighInputLatency,
    AccessibilityUnsupported,
    SafeAreaTooSmall,
    TouchLayoutInvalid,
    PersistenceRoundTripFailed,
    ShareFingerprintInvalid
};

inline constexpr std::size_t MaximumDiagnostics = 64;

struct DiagnosticEntry final
{
    DiagnosticCode Code = DiagnosticCode::None;
    DiagnosticSeverity Severity = DiagnosticSeverity::Info;
    ControlAction Action = ControlAction::None;
    DeviceKind Device = DeviceKind::Unknown;
    double Value = 0.0;
    bool UserActionRequired = false;
    bool Valid = false;
};

struct DiagnosticReport final
{
    std::array<DiagnosticEntry, MaximumDiagnostics> Entries{};
    std::size_t Count = 0;
    std::size_t Info = 0;
    std::size_t Warnings = 0;
    std::size_t Errors = 0;
    std::size_t Blocking = 0;
    bool Truncated = false;
    bool Valid = false;

    [[nodiscard]] bool Ready() const noexcept { return Valid && Blocking == 0 && Errors == 0; }
};

inline void AddDiagnostic(DiagnosticReport& report, DiagnosticEntry entry) noexcept
{
    if (!entry.Valid) return;
    if (report.Count >= MaximumDiagnostics)
    {
        report.Truncated = true;
        return;
    }
    report.Entries[report.Count++] = entry;
    switch (entry.Severity)
    {
    case DiagnosticSeverity::Info: ++report.Info; break;
    case DiagnosticSeverity::Warning: ++report.Warnings; break;
    case DiagnosticSeverity::Error: ++report.Errors; break;
    case DiagnosticSeverity::Blocking: ++report.Blocking; break;
    }
}

inline DiagnosticEntry MakeDiagnostic(DiagnosticCode code, DiagnosticSeverity severity,
                                      bool actionRequired, double value = 0.0,
                                      ControlAction action = ControlAction::None,
                                      DeviceKind device = DeviceKind::Unknown) noexcept
{
    return {code, severity, action, device, value, actionRequired, true};
}

inline DiagnosticReport DiagnoseControls(const PersistedControlProfile& profile,
                                          const DeviceSession* devices = nullptr,
                                          const LatencyReport* latency = nullptr,
                                          const SafeAreaReview* safeArea = nullptr) noexcept
{
    DiagnosticReport report;
    if (!profile.Valid())
    {
        AddDiagnostic(report, MakeDiagnostic(DiagnosticCode::ProfileInvalid,
            DiagnosticSeverity::Blocking, true));
        report.Valid = true;
        return report;
    }
    const auto audit = profile.Bindings.Audit();
    if (!audit.Valid)
        AddDiagnostic(report, MakeDiagnostic(DiagnosticCode::ProfileInvalid,
            DiagnosticSeverity::Blocking, true));
    const auto conflicts = AnalyzeConflicts(profile.Bindings);
    if (!conflicts.Valid || conflicts.Blocking > 0)
        AddDiagnostic(report, MakeDiagnostic(DiagnosticCode::BindingConflict,
            DiagnosticSeverity::Blocking, true, static_cast<double>(conflicts.Blocking)));
    else if (conflicts.Recoverable > 0)
        AddDiagnostic(report, MakeDiagnostic(DiagnosticCode::BindingConflict,
            DiagnosticSeverity::Warning, true, static_cast<double>(conflicts.Recoverable)));
    if (!audit.HasDrivingSet)
        AddDiagnostic(report, MakeDiagnostic(DiagnosticCode::MissingDrivingAction,
            DiagnosticSeverity::Blocking, true));
    if (!audit.HasMenuSet)
        AddDiagnostic(report, MakeDiagnostic(DiagnosticCode::MissingMenuAction,
            DiagnosticSeverity::Blocking, true));
    if (audit.ReservedControls > 0)
        AddDiagnostic(report, MakeDiagnostic(DiagnosticCode::ReservedBinding,
            DiagnosticSeverity::Blocking, true, static_cast<double>(audit.ReservedControls)));

    const auto gamepad = AuditGamepadProfile(profile.Bindings);
    if (gamepad.GamepadBindings > 0 && !profile.GamepadAxes.Steering.Validated)
        AddDiagnostic(report, MakeDiagnostic(DiagnosticCode::GamepadCalibrationUnverified,
            DiagnosticSeverity::Warning, true, 0.0, ControlAction::Steer, DeviceKind::Gamepad));
    for (const auto& curve : {profile.GamepadAxes.SteeringCurve,
                             profile.GamepadAxes.ThrottleCurve,
                             profile.GamepadAxes.BrakeCurve})
    {
        const auto review = AuditCurve(curve);
        if (!review.Valid || !review.Monotonic)
        {
            AddDiagnostic(report, MakeDiagnostic(DiagnosticCode::CurveNonMonotonic,
                DiagnosticSeverity::Error, true, review.MinimumSlope));
            break;
        }
    }

    if (devices)
    {
        double deviceNow = 0.0;
        for (std::size_t i = 0; i < devices->Size(); ++i)
        {
            const auto* activity = devices->At(i);
            if (activity) deviceNow = std::max(deviceNow, activity->LastActivitySeconds);
        }
        const auto fleet = ReviewDeviceFleet(*devices, deviceNow);
        if (devices->Size() == 0)
            AddDiagnostic(report, MakeDiagnostic(DiagnosticCode::DeviceUnavailable,
                DiagnosticSeverity::Blocking, true));
        else if (fleet.Valid && fleet.Unreliable > 0)
            AddDiagnostic(report, MakeDiagnostic(DiagnosticCode::DeviceUnreliable,
                DiagnosticSeverity::Warning, true, static_cast<double>(fleet.Unreliable)));
    }
    if (latency && latency->Valid && latency->P95DispatchMs > 60.0)
        AddDiagnostic(report, MakeDiagnostic(DiagnosticCode::HighInputLatency,
            latency->P95DispatchMs > 120.0 ? DiagnosticSeverity::Error : DiagnosticSeverity::Warning,
            true, latency->P95DispatchMs));
    if (safeArea && safeArea->Valid && !safeArea->Readable)
        AddDiagnostic(report, MakeDiagnostic(DiagnosticCode::SafeAreaTooSmall,
            DiagnosticSeverity::Warning, true, safeArea->Adjusted.Width()));

    const auto share = BuildProfileShareCode(profile);
    if (!share.Valid || share.AuthorizesImport || share.ContainsPersonalData)
        AddDiagnostic(report, MakeDiagnostic(DiagnosticCode::ShareFingerprintInvalid,
            DiagnosticSeverity::Error, true));

    const auto serialized = SerializeProfile(profile);
    const auto roundTrip = ParseProfile(serialized);
    if (serialized.empty() || !roundTrip.Valid || SerializeProfile(roundTrip.Profile) != serialized)
        AddDiagnostic(report, MakeDiagnostic(DiagnosticCode::PersistenceRoundTripFailed,
            DiagnosticSeverity::Blocking, true));

    report.Valid = true;
    return report;
}

inline std::string_view DiagnosticName(DiagnosticCode code) noexcept
{
    switch (code)
    {
    case DiagnosticCode::ProfileInvalid: return "profile_invalid";
    case DiagnosticCode::BindingConflict: return "binding_conflict";
    case DiagnosticCode::MissingDrivingAction: return "missing_driving_action";
    case DiagnosticCode::MissingMenuAction: return "missing_menu_action";
    case DiagnosticCode::ReservedBinding: return "reserved_binding";
    case DiagnosticCode::GamepadCalibrationUnverified: return "gamepad_calibration_unverified";
    case DiagnosticCode::CurveNonMonotonic: return "curve_non_monotonic";
    case DiagnosticCode::DeviceUnavailable: return "device_unavailable";
    case DiagnosticCode::DeviceUnreliable: return "device_unreliable";
    case DiagnosticCode::HighInputLatency: return "high_input_latency";
    case DiagnosticCode::AccessibilityUnsupported: return "accessibility_unsupported";
    case DiagnosticCode::SafeAreaTooSmall: return "safe_area_too_small";
    case DiagnosticCode::TouchLayoutInvalid: return "touch_layout_invalid";
    case DiagnosticCode::PersistenceRoundTripFailed: return "persistence_roundtrip_failed";
    case DiagnosticCode::ShareFingerprintInvalid: return "share_fingerprint_invalid";
    case DiagnosticCode::None: break;
    }
    return "none";
}

} // namespace latebrake::controls
