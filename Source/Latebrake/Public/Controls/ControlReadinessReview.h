#pragma once

#include "Controls/ControlDiagnostics.h"
#include "Controls/ControlErgonomicsReview.h"
#include "Controls/ControlReliabilityReview.h"
#include "Controls/ControlBindingAnalytics.h"
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
enum class ReadinessTier : std::uint8_t
{
    Blocked,
    ConfigurationOnly,
    PortableReady,
    RuntimeAdapterPending,
    Qualified
};

struct ReadinessEvidence final
{
    bool PortableCompilePassed = false;
    bool PortableTestsPassed = false;
    bool PersistenceRoundTripPassed = false;
    bool InputDeviceObserved = false;
    bool CalibrationEvidenceAvailable = false;
    bool RuntimeAdapterConnected = false;
    bool NativeRuntimeTested = false;
    bool PackagedBuildTested = false;
};

struct ControlReadinessReport final
{
    ReadinessTier Tier = ReadinessTier::Blocked;
    DiagnosticReport Diagnostics{};
    BindingAnalytics Bindings{};
    ErgonomicsReview Ergonomics{};
    ReliabilityReport Reliability{};
    ReadinessEvidence Evidence{};
    std::size_t BlockingReasons = 0;
    std::size_t Warnings = 0;
    bool ProfileReady = false;
    bool PortableReady = false;
    bool RuntimeQualified = false;
    bool ChangesRaceRules = false;
    bool ClaimsNativeQualification = false;
    bool Valid = false;
};

inline ControlReadinessReport ReviewControlReadiness(
    const PersistedControlProfile& profile,
    ReadinessEvidence evidence,
    const ReliabilityReport* reliability = nullptr) noexcept
{
    ControlReadinessReport report;
    report.Evidence = evidence;
    report.Diagnostics = DiagnoseControls(profile);
    report.Bindings = AnalyzeBindings(profile.Bindings);
    report.Ergonomics = ReviewErgonomics(profile);
    if (reliability) report.Reliability = *reliability;
    if (!report.Diagnostics.Valid || !report.Bindings.Valid || !report.Ergonomics.Valid)
        return report;

    report.BlockingReasons = report.Diagnostics.Blocking + report.Diagnostics.Errors;
    report.Warnings = report.Diagnostics.Warnings;
    if (report.Bindings.RequiredCoverageRatio < 1.0) ++report.BlockingReasons;
    if (report.Bindings.BlockingConflicts > 0) ++report.BlockingReasons;
    if (report.Ergonomics.OverallScore < 0.35) ++report.BlockingReasons;
    if (reliability && reliability->Valid && reliability->EnoughEvidence && !reliability->SafeForDriving)
        ++report.BlockingReasons;

    report.ProfileReady = report.BlockingReasons == 0 && profile.Valid();
    report.PortableReady = report.ProfileReady && evidence.PortableCompilePassed &&
                           evidence.PortableTestsPassed && evidence.PersistenceRoundTripPassed;
    report.RuntimeQualified = report.PortableReady && evidence.RuntimeAdapterConnected &&
                              evidence.NativeRuntimeTested && evidence.PackagedBuildTested;
    report.ChangesRaceRules = false;
    report.ClaimsNativeQualification = report.RuntimeQualified;

    if (!report.ProfileReady)
        report.Tier = ReadinessTier::Blocked;
    else if (!evidence.PortableCompilePassed || !evidence.PortableTestsPassed)
        report.Tier = ReadinessTier::ConfigurationOnly;
    else if (!evidence.RuntimeAdapterConnected)
        report.Tier = ReadinessTier::PortableReady;
    else if (!report.RuntimeQualified)
        report.Tier = ReadinessTier::RuntimeAdapterPending;
    else
        report.Tier = ReadinessTier::Qualified;

    report.Valid = true;
    return report;
}

inline bool MayClaimPortableControlsReady(const ControlReadinessReport& report) noexcept
{
    return report.Valid && report.PortableReady && report.Tier >= ReadinessTier::PortableReady;
}

inline bool MayClaimNativeControlsQualified(const ControlReadinessReport& report) noexcept
{
    return report.Valid && report.RuntimeQualified && report.Tier == ReadinessTier::Qualified &&
           report.Evidence.NativeRuntimeTested && report.Evidence.PackagedBuildTested;
}

} // namespace latebrake::controls
