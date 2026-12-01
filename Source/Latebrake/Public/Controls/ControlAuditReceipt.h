#pragma once

#include "Controls/ControlReadinessReview.h"
#include "Controls/ControlProfileShareCode.h"
#include <cstdint>
#include <string>

namespace latebrake::controls
{
struct ControlAuditReceipt final
{
    std::uint64_t ProfileFingerprint = 0;
    std::uint64_t ProfileRevision = 0;
    std::uint64_t ContentRevision = 0;
    std::uint64_t ReceiptHash = 0;
    ReadinessTier Tier = ReadinessTier::Blocked;
    std::size_t BlockingReasons = 0;
    std::size_t Warnings = 0;
    bool PortableReady = false;
    bool RuntimeQualified = false;
    bool ReadOnlyEvidence = true;
    bool Valid = false;
};

inline std::uint64_t MixReceipt(std::uint64_t hash, std::uint64_t value) noexcept
{
    hash ^= value + 0x9e3779b97f4a7c15ull + (hash << 6) + (hash >> 2);
    hash ^= hash >> 29;
    hash *= 0xbf58476d1ce4e5b9ull;
    return hash;
}

inline ControlAuditReceipt BuildAuditReceipt(const PersistedControlProfile& profile,
                                             const ControlReadinessReport& readiness) noexcept
{
    ControlAuditReceipt receipt;
    if (!profile.Valid() || !readiness.Valid) return receipt;
    const auto share = BuildProfileShareCode(profile);
    if (!share.Valid) return receipt;
    receipt.ProfileFingerprint = share.Fingerprint;
    receipt.ProfileRevision = profile.Identity.Revision;
    receipt.ContentRevision = profile.ContentRevision;
    receipt.Tier = readiness.Tier;
    receipt.BlockingReasons = readiness.BlockingReasons;
    receipt.Warnings = readiness.Warnings;
    receipt.PortableReady = readiness.PortableReady;
    receipt.RuntimeQualified = readiness.RuntimeQualified;
    std::uint64_t hash = 0x4c425f434f4e5452ull;
    hash = MixReceipt(hash, receipt.ProfileFingerprint);
    hash = MixReceipt(hash, receipt.ProfileRevision);
    hash = MixReceipt(hash, receipt.ContentRevision);
    hash = MixReceipt(hash, static_cast<std::uint64_t>(receipt.Tier));
    hash = MixReceipt(hash, receipt.BlockingReasons);
    hash = MixReceipt(hash, receipt.Warnings);
    hash = MixReceipt(hash, receipt.PortableReady ? 1u : 0u);
    hash = MixReceipt(hash, receipt.RuntimeQualified ? 1u : 0u);
    receipt.ReceiptHash = hash;
    receipt.Valid = true;
    return receipt;
}

inline std::string AuditReceiptText(const ControlAuditReceipt& receipt)
{
    if (!receipt.Valid) return {};
    std::string out = "LB-CONTROL-AUDIT/1\n";
    out += "profile=" + std::to_string(receipt.ProfileFingerprint) + "\n";
    out += "profile_revision=" + std::to_string(receipt.ProfileRevision) + "\n";
    out += "content_revision=" + std::to_string(receipt.ContentRevision) + "\n";
    out += "tier=" + std::to_string(static_cast<unsigned>(receipt.Tier)) + "\n";
    out += "blocking=" + std::to_string(receipt.BlockingReasons) + "\n";
    out += "warnings=" + std::to_string(receipt.Warnings) + "\n";
    out += "portable_ready=" + std::to_string(receipt.PortableReady ? 1 : 0) + "\n";
    out += "runtime_qualified=" + std::to_string(receipt.RuntimeQualified ? 1 : 0) + "\n";
    out += "read_only=1\n";
    out += "receipt=" + std::to_string(receipt.ReceiptHash) + "\n";
    return out;
}

} // namespace latebrake::controls
