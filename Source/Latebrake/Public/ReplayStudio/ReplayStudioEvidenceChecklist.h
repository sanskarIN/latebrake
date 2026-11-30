#pragma once
#include "ReplayStudio/ReplayStudioReviewSnapshot.h"
#include "ReplayStudio/ReplayStudioSessionVerifier.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::studio {

// A finite list of user-understandable review gates. This is a QA checklist
// for a screen displaying evidence, not a substitute for native Unreal QA.
enum class EvidenceGate : std::uint8_t {
    FrozenSource, FullSixCarRoster, MonotonicFrames, ConsistentStatistics,
    ConsistentTraffic, ContentFingerprint, ObservationCoverage,
    RoadContactConfidence, MotionContinuity, ImportedSourceDisclosure,
    AdvisoryAuthorityBoundary, LocalNativeRenderer, NativeGameplayTest
};
enum class EvidenceGateResult : std::uint8_t {
    Pass, Warning, Fail, NotEvaluated
};
inline constexpr std::size_t EvidenceGateCount=13;

inline const char* EvidenceGateTitle(EvidenceGate gate) noexcept {
    switch(gate) {
    case EvidenceGate::FrozenSource:return "Frozen recording";
    case EvidenceGate::FullSixCarRoster:return "Six-car source roster";
    case EvidenceGate::MonotonicFrames:return "Chronological frames";
    case EvidenceGate::ConsistentStatistics:return "Session measurements";
    case EvidenceGate::ConsistentTraffic:return "Traffic readout";
    case EvidenceGate::ContentFingerprint:return "Source fingerprint";
    case EvidenceGate::ObservationCoverage:return "Observation coverage";
    case EvidenceGate::RoadContactConfidence:return "Road-contact confidence";
    case EvidenceGate::MotionContinuity:return "Observed motion residual";
    case EvidenceGate::ImportedSourceDisclosure:return "Imported-data disclosure";
    case EvidenceGate::AdvisoryAuthorityBoundary:return "Gameplay authority separation";
    case EvidenceGate::LocalNativeRenderer:return "Native UI confirmation";
    case EvidenceGate::NativeGameplayTest:return "Installed-game acceptance";
    }
    return "Unknown";
}
inline const char* EvidenceGateExplanation(EvidenceGate gate) noexcept {
    switch(gate) {
    case EvidenceGate::FrozenSource:return "Only a sealed replay can be reviewed; live actors are never edited.";
    case EvidenceGate::FullSixCarRoster:return "All six observations use stable source identities and the same frame.";
    case EvidenceGate::MonotonicFrames:return "Clock and frame order were checked without extrapolating gaps.";
    case EvidenceGate::ConsistentStatistics:return "Reported averages agree with recorded source samples.";
    case EvidenceGate::ConsistentTraffic:return "Observed separation is descriptive, not a position verdict.";
    case EvidenceGate::ContentFingerprint:return "Digest detects changed bytes; it does not authenticate the engine.";
    case EvidenceGate::ObservationCoverage:return "Short windows are disclosed before broad review statements.";
    case EvidenceGate::RoadContactConfidence:return "Sampled road-contact confidence is not physical collision proof.";
    case EvidenceGate::MotionContinuity:return "Measured positions and velocities are compared with bounded error.";
    case EvidenceGate::ImportedSourceDisclosure:return "External archives are explicitly disclosed as untrusted.";
    case EvidenceGate::AdvisoryAuthorityBoundary:return "No official timing, awards, control, or progression is changed.";
    case EvidenceGate::LocalNativeRenderer:return "Portable tests cannot verify the installed Unreal renderer.";
    case EvidenceGate::NativeGameplayTest:return "Only an in-engine playtest can verify actual gameplay presentation.";
    }
    return "No evidence";
}

struct EvidenceGateRow final {
    bool valid=false;
    EvidenceGate gate=EvidenceGate::FrozenSource;
    EvidenceGateResult result=EvidenceGateResult::NotEvaluated;
    const char* title="";
    const char* explanation="";
    std::uint64_t supportingFrames=0;
    double observedSeconds=0.0;
    bool isNativeQualification=false;
    bool modifiesSource=false;
};

struct EvidenceChecklist final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::size_t count=0;
    std::size_t passes=0;
    std::size_t warnings=0;
    std::size_t failures=0;
    std::size_t notEvaluated=0;
    std::array<EvidenceGateRow,EvidenceGateCount> rows{};
    bool canShowReadOnlySummary=false;
    bool portableTestsReplaceNativeApproval=false;
    bool authorizesOfficialResults=false;
    bool changesSaveData=false;
    const EvidenceGateRow* At(std::size_t index) const noexcept {
        return index<count?&rows[index]:nullptr;
    }
};

inline bool ValidGateRow(const EvidenceGateRow& row) noexcept {
    return row.valid&&row.title&&row.explanation&&
        Finite(row.observedSeconds)&&row.observedSeconds>=0.0&&
        !row.modifiesSource;
}

inline EvidenceChecklist BuildEvidenceChecklist(const Session& session) noexcept {
    EvidenceChecklist checklist;
    checklist.attempt=session.Readout().attempt;
    const auto verified=VerifyReplaySession(session,0.3);
    const auto trajectory=DiagnoseTrajectory(session.Frames());
    const auto& readout=session.Readout();
    const auto& frame=session.Frames();
    const auto add=[&](EvidenceGate gate,EvidenceGateResult result,
        bool nativeQualification=false) noexcept {
        const auto index=checklist.count++;
        auto& row=checklist.rows[index];
        row.valid=true;
        row.gate=gate;
        row.result=result;
        row.title=EvidenceGateTitle(gate);
        row.explanation=EvidenceGateExplanation(gate);
        row.supportingFrames=frame.Size();
        row.observedSeconds=readout.valid?
            std::max(0.0,readout.lastSeconds-readout.firstSeconds):0.0;
        row.isNativeQualification=nativeQualification;
        switch(result) {
        case EvidenceGateResult::Pass:++checklist.passes;break;
        case EvidenceGateResult::Warning:++checklist.warnings;break;
        case EvidenceGateResult::Fail:++checklist.failures;break;
        case EvidenceGateResult::NotEvaluated:++checklist.notEvaluated;break;
        }
    };
    add(EvidenceGate::FrozenSource,session.Sealed()&&readout.valid?
        EvidenceGateResult::Pass:EvidenceGateResult::Fail);
    bool roster=frame.Size()>=2;
    for(std::size_t i=0;roster&&i<frame.Size();++i)
        roster=ValidateFrame(*frame.At(i))==Reject::None;
    add(EvidenceGate::FullSixCarRoster,roster?
        EvidenceGateResult::Pass:EvidenceGateResult::Fail);
    bool chronological=roster;
    for(std::size_t i=1;chronological&&i<frame.Size();++i)
        chronological=ValidateTransition(*frame.At(i-1),*frame.At(i))==Reject::None;
    add(EvidenceGate::MonotonicFrames,chronological?
        EvidenceGateResult::Pass:EvidenceGateResult::Fail);
    add(EvidenceGate::ConsistentStatistics,verified.complete&&
        verified.consistent&&session.Statistics().valid?
        EvidenceGateResult::Pass:EvidenceGateResult::Fail);
    add(EvidenceGate::ConsistentTraffic,verified.consistent&&
        session.Traffic().valid?EvidenceGateResult::Pass:EvidenceGateResult::Fail);
    add(EvidenceGate::ContentFingerprint,verified.digest.valid?
        EvidenceGateResult::Pass:EvidenceGateResult::Warning);
    add(EvidenceGate::ObservationCoverage,frame.Size()>=40&&
        readout.valid&&readout.lastSeconds-readout.firstSeconds>=2.0?
        EvidenceGateResult::Pass:EvidenceGateResult::Warning);
    bool confident=true;
    if(!frame.Size())confident=false;
    for(const auto& car:session.Statistics().cars)
        confident&=car.valid&&car.minimumRoadConfidence>=0.9;
    add(EvidenceGate::RoadContactConfidence,confident?
        EvidenceGateResult::Pass:EvidenceGateResult::Warning);
    add(EvidenceGate::MotionContinuity,trajectory.valid&&
        trajectory.allCarsSufficient?EvidenceGateResult::Pass:
        EvidenceGateResult::Warning);
    add(EvidenceGate::ImportedSourceDisclosure,session.Imported()?
        EvidenceGateResult::Warning:EvidenceGateResult::Pass);
    add(EvidenceGate::AdvisoryAuthorityBoundary,
        readout.changesOfficialTiming||readout.changesAwards||
        readout.changesProgressSave||readout.givesDrivingInput?
        EvidenceGateResult::Fail:EvidenceGateResult::Pass);
    // No portable C++ test can truthfully assert an Unreal build/run.
    add(EvidenceGate::LocalNativeRenderer,EvidenceGateResult::NotEvaluated,true);
    add(EvidenceGate::NativeGameplayTest,EvidenceGateResult::NotEvaluated,true);
    checklist.valid=checklist.count==EvidenceGateCount;
    checklist.canShowReadOnlySummary=checklist.valid&&
        checklist.failures==0&&session.Sealed()&&
        verified.complete&&verified.consistent;
    return checklist;
}

inline bool ValidateEvidenceChecklist(const EvidenceChecklist& checklist) noexcept {
    if(!checklist.valid||checklist.count!=EvidenceGateCount||
       checklist.passes+checklist.warnings+checklist.failures+
       checklist.notEvaluated!=checklist.count||
       checklist.portableTestsReplaceNativeApproval||
       checklist.authorizesOfficialResults||checklist.changesSaveData)return false;
    std::size_t native=0;
    for(std::size_t i=0;i<checklist.count;++i){
        const auto& row=checklist.rows[i];
        if(!ValidGateRow(row)||
           static_cast<unsigned>(row.gate)!=static_cast<unsigned>(i))return false;
        if(row.isNativeQualification){
            ++native;
            if(row.result!=EvidenceGateResult::NotEvaluated)return false;
        }
    }
    return native==2;
}

} // namespace latebrake::studio
