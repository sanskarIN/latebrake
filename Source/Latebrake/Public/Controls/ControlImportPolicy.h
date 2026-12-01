#pragma once

#include "Controls/ControlProfileMigration.h"
#include "Controls/ControlProfileShareCode.h"
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace latebrake::controls
{
enum class ImportDecision : std::uint8_t
{
    Reject,
    AcceptExact,
    AcceptAfterMigration,
    AcceptWithWarnings
};

struct ImportPolicy final
{
    bool AllowOlderVersions = true;
    bool RequireChecksum = true;
    bool RejectReservedBindings = true;
    bool RejectBlockingConflicts = true;
    bool RequireDrivingCoverage = true;
    bool RequireMenuCoverage = true;
    bool MarkImported = true;

    [[nodiscard]] bool Valid() const noexcept { return true; }
};

struct ImportReview final
{
    ImportDecision Decision = ImportDecision::Reject;
    ProfileLoadFault LoadFault = ProfileLoadFault::None;
    MigrationFault Migration = MigrationFault::None;
    std::size_t Warnings = 0;
    std::size_t BlockingConflicts = 0;
    std::size_t ReservedBindings = 0;
    std::uint32_t SourceVersion = 0;
    std::uint32_t TargetVersion = 0;
    ProfileShareCode Fingerprint{};
    PersistedControlProfile Candidate{};
    bool Valid = false;
};

inline ImportReview ReviewImport(std::string_view text, ImportPolicy policy = {})
{
    ImportReview review;
    if (!policy.Valid() || text.empty()) return review;
    auto loaded = ParseProfile(text);
    if (!loaded.Valid)
    {
        review.LoadFault = loaded.Fault;
        return review;
    }
    review.SourceVersion = loaded.Profile.Identity.Version;
    review.TargetVersion = CurrentControlProfileVersion;
    if (loaded.Profile.Identity.Version < CurrentControlProfileVersion)
    {
        if (!policy.AllowOlderVersions) return review;
        const auto migration = MigrateProfile(loaded.Profile);
        review.Migration = migration.Fault;
        if (!migration.Valid) return review;
        review.Warnings += migration.Changed ? 1u : 0u;
    }
    const auto audit = loaded.Profile.Bindings.Audit();
    const auto conflicts = AnalyzeConflicts(loaded.Profile.Bindings);
    if (!audit.Valid || !conflicts.Valid) return review;
    review.BlockingConflicts = conflicts.Blocking;
    review.ReservedBindings = audit.ReservedControls;
    if (policy.RejectBlockingConflicts && conflicts.Blocking > 0) return review;
    if (policy.RejectReservedBindings && audit.ReservedControls > 0) return review;
    if (policy.RequireDrivingCoverage && !audit.HasDrivingSet) return review;
    if (policy.RequireMenuCoverage && !audit.HasMenuSet) return review;
    if (policy.MarkImported) loaded.Profile.Imported = true;
    review.Fingerprint = BuildProfileShareCode(loaded.Profile);
    if (!review.Fingerprint.Valid || review.Fingerprint.AuthorizesImport ||
        review.Fingerprint.ContainsPersonalData) return review;
    review.Candidate = std::move(loaded.Profile);
    review.Decision = review.SourceVersion < CurrentControlProfileVersion ?
        ImportDecision::AcceptAfterMigration :
        (review.Warnings > 0 ? ImportDecision::AcceptWithWarnings : ImportDecision::AcceptExact);
    review.Valid = true;
    return review;
}

} // namespace latebrake::controls
