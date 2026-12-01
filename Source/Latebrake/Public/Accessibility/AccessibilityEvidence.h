#pragma once

#include "Accessibility/Diagnostics.h"
#include "Accessibility/ProfileCodec.h"

#include <cstdint>

namespace latebrake::accessibility
{
struct AccessibilityEvidenceReceipt final
{
    std::uint32_t schema = 1;
    std::uint64_t profileChecksum = 0;
    std::uint64_t profileRevision = 0;
    std::uint32_t diagnosticErrors = 0;
    std::uint32_t diagnosticWarnings = 0;
    bool profileValid = false;
    bool sourceOnly = true;
    bool nativeDeviceQualified = false;

    bool Valid() const noexcept
    {
        return schema == 1 &&
               profileChecksum != 0 &&
               profileRevision != 0 &&
               sourceOnly &&
               !nativeDeviceQualified;
    }
};

inline AccessibilityEvidenceReceipt BuildAccessibilityEvidence(
    const ControlProfile& profile,
    const InputDeviceTracker* tracker = nullptr)
{
    AccessibilityEvidenceReceipt receipt;
    const auto snapshot = EncodeProfileSnapshot(profile);
    if (!SnapshotEnvelopeValid(snapshot))
    {
        return receipt;
    }
    const auto diagnostics = DiagnoseProfile(profile, tracker);
    receipt.profileChecksum = snapshot.header.checksum;
    receipt.profileRevision = profile.revision;
    receipt.diagnosticErrors = static_cast<std::uint32_t>(
        diagnostics.CountSeverity(DiagnosticSeverity::Error));
    receipt.diagnosticWarnings = static_cast<std::uint32_t>(
        diagnostics.CountSeverity(DiagnosticSeverity::Warning));
    receipt.profileValid = !diagnostics.HasErrors();
    return receipt;
}

inline bool SameProfileEvidence(
    const AccessibilityEvidenceReceipt& left,
    const AccessibilityEvidenceReceipt& right) noexcept
{
    return left.Valid() &&
           right.Valid() &&
           left.profileChecksum == right.profileChecksum &&
           left.profileRevision == right.profileRevision;
}
} // namespace latebrake::accessibility
