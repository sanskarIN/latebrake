#pragma once
#include "ReplayStudio/ReplayStudioEvidenceChecklist.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::studio {

// Compare two independently selected source-evidence checklists. This does
// not claim that they occurred in chronological order; the user provides
// baseline and candidate explicitly. Native qualification is never inferred.
struct EvidenceChange final {
    bool valid=false;
    EvidenceGate gate=EvidenceGate::FrozenSource;
    EvidenceGateResult baseline=EvidenceGateResult::NotEvaluated;
    EvidenceGateResult candidate=EvidenceGateResult::NotEvaluated;
    bool sourceQualityImproved=false;
    bool sourceQualityRegressed=false;
    bool establishesDrivingSkill=false;
    bool givesOfficialCertification=false;
};
struct EvidenceChangeReport final {
    bool valid=false;
    std::uint64_t baselineAttempt=0;
    std::uint64_t candidateAttempt=0;
    std::size_t count=0;
    std::size_t improved=0;
    std::size_t regressed=0;
    std::size_t unchanged=0;
    std::array<EvidenceChange,EvidenceGateCount> changes{};
    bool bothSourcesQualifiedForSummary=false;
    bool sourceAuthenticityEstablished=false;
    bool officialRaceResultsCompared=false;
    const EvidenceChange* At(std::size_t index) const noexcept {
        return index<count?&changes[index]:nullptr;
    }
};

inline int EvidenceQualityRank(EvidenceGateResult result) noexcept {
    switch(result){
    case EvidenceGateResult::Pass:return 3;
    case EvidenceGateResult::Warning:return 2;
    case EvidenceGateResult::Fail:return 1;
    case EvidenceGateResult::NotEvaluated:return 0;
    }
    return 0;
}

inline EvidenceChangeReport CompareEvidenceChecklists(
    const EvidenceChecklist& baseline,
    const EvidenceChecklist& candidate) noexcept {
    EvidenceChangeReport report;
    if(!ValidateEvidenceChecklist(baseline)||
       !ValidateEvidenceChecklist(candidate))return report;
    report.baselineAttempt=baseline.attempt;
    report.candidateAttempt=candidate.attempt;
    report.bothSourcesQualifiedForSummary=
        baseline.canShowReadOnlySummary&&candidate.canShowReadOnlySummary;
    for(std::size_t index=0;index<EvidenceGateCount;++index){
        const auto& first=baseline.rows[index];
        const auto& second=candidate.rows[index];
        if(first.gate!=second.gate)return {};
        if(first.result==second.result){++report.unchanged;continue;}
        EvidenceChange change;
        change.valid=true;
        change.gate=first.gate;
        change.baseline=first.result;
        change.candidate=second.result;
        // "Not evaluated" is a separate epistemic state, not a poor score.
        // Crossing it in either direction is not evidence of improvement.
        if(first.result!=EvidenceGateResult::NotEvaluated&&
           second.result!=EvidenceGateResult::NotEvaluated){
            change.sourceQualityImproved=
                EvidenceQualityRank(second.result)>EvidenceQualityRank(first.result);
            change.sourceQualityRegressed=
                EvidenceQualityRank(second.result)<EvidenceQualityRank(first.result);
        }
        report.improved+=static_cast<std::size_t>(change.sourceQualityImproved);
        report.regressed+=static_cast<std::size_t>(change.sourceQualityRegressed);
        report.changes[report.count++]=change;
    }
    report.valid=true;
    return report;
}

inline EvidenceChangeReport CompareSessionEvidence(const Session& baseline,
    const Session& candidate) noexcept {
    return CompareEvidenceChecklists(
        BuildEvidenceChecklist(baseline),BuildEvidenceChecklist(candidate));
}

inline bool ValidateEvidenceChanges(const EvidenceChangeReport& report) noexcept {
    if(!report.valid||report.count>EvidenceGateCount||
       report.unchanged+report.count!=EvidenceGateCount||
       report.improved+report.regressed>report.count||
       report.sourceAuthenticityEstablished||
       report.officialRaceResultsCompared)return false;
    std::array<bool,EvidenceGateCount> seen{};
    std::size_t improved=0,regressed=0;
    for(std::size_t index=0;index<report.count;++index){
        const auto& row=report.changes[index];
        const auto ordinal=static_cast<std::size_t>(row.gate);
        if(!row.valid||ordinal>=EvidenceGateCount||seen[ordinal]||
           row.baseline==row.candidate||row.establishesDrivingSkill||
           row.givesOfficialCertification||
           (row.sourceQualityImproved&&row.sourceQualityRegressed))return false;
        if(row.baseline==EvidenceGateResult::NotEvaluated||
           row.candidate==EvidenceGateResult::NotEvaluated){
            if(row.sourceQualityImproved||row.sourceQualityRegressed)return false;
        }
        seen[ordinal]=true;
        improved+=static_cast<std::size_t>(row.sourceQualityImproved);
        regressed+=static_cast<std::size_t>(row.sourceQualityRegressed);
    }
    return improved==report.improved&&regressed==report.regressed;
}

} // namespace latebrake::studio
