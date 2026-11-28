#pragma once
#include "ReplayStudio/ReplayStudioPracticePlan.h"
#include "ReplayStudio/ReplayStudioTrajectoryDiagnostics.h"
#include "ReplayStudio/ReplayStudioSessionTrends.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::studio {

// One immutable, evidence-linked Results screen model for the actual game.
// It is deliberately safe to evaluate after a race ends and cannot mutate
// the capture, the world, input, timing, physics or progression.
enum class ReviewConfidence : std::uint8_t {
    NoSource, ShortSource, LimitedSource, SourceConsistent, ImportedUntrusted
};

inline const char* ReviewConfidenceName(ReviewConfidence confidence) noexcept {
    switch(confidence){
    case ReviewConfidence::NoSource:return "NO SOURCE";
    case ReviewConfidence::ShortSource:return "SHORT OBSERVATION";
    case ReviewConfidence::LimitedSource:return "LIMITED EVIDENCE";
    case ReviewConfidence::SourceConsistent:return "CONSISTENT SAMPLE";
    case ReviewConfidence::ImportedUntrusted:return "IMPORTED, UNTRUSTED";
    }
    return "UNAVAILABLE";
}

struct ReviewCarRow final {
    bool valid=false;
    int slot=-1;
    std::uint64_t observedActor=0;
    std::uint64_t observedFrames=0;
    double meanSpeedKmh=0.0;
    double peakSpeedKmh=0.0;
    double distanceMeters=0.0;
    double brakeShare=0.0;
    double throttleShare=0.0;
    double minimumSampledRoadConfidence=0.0;
    double trajectoryMeanResidualCm=0.0;
    double trajectoryMaximumResidualCm=0.0;
    double nearestObservedOpponentMeters=0.0;
    bool adequateForInterpretation=false;
    bool officialResultPositionKnown=false;
    bool gameplayActorModified=false;
};

struct ReviewSnapshot final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::size_t observedFrames=0;
    double firstSeconds=0.0;
    double lastSeconds=0.0;
    double sampledSeconds=0.0;
    std::array<ReviewCarRow,CarCount> cars{};
    std::size_t insightCount=0;
    std::size_t practiceGoalCount=0;
    std::size_t warnings=0;
    ReviewConfidence confidence=ReviewConfidence::NoSource;
    bool provenanceAudited=false;
    bool sourceContentFingerprinted=false;
    bool nativeEngineOriginProven=false;
    bool samplesImported=false;
    bool qualifiesOfficialRaceResult=false;
    bool controlsLiveRace=false;
    bool changesProgressSave=false;
    const ReviewCarRow* At(int slot) const noexcept {
        return ValidSlot(slot)?&cars[static_cast<std::size_t>(slot)]:nullptr;
    }
};

inline bool ValidReviewCarRow(const ReviewCarRow& row) noexcept {
    return row.valid&&ValidSlot(row.slot)&&row.observedActor>0&&
        row.observedFrames>=2&&Finite(row.meanSpeedKmh)&&
        row.meanSpeedKmh>=0.0&&Finite(row.peakSpeedKmh)&&
        row.peakSpeedKmh>=row.meanSpeedKmh&&Finite(row.distanceMeters)&&
        row.distanceMeters>=0.0&&Finite(row.brakeShare)&&
        row.brakeShare>=0.0&&row.brakeShare<=1.0&&
        Finite(row.throttleShare)&&row.throttleShare>=0.0&&
        row.throttleShare<=1.0&&Finite(row.minimumSampledRoadConfidence)&&
        row.minimumSampledRoadConfidence>=0.8&&
        row.minimumSampledRoadConfidence<=1.0&&
        Finite(row.trajectoryMeanResidualCm)&&row.trajectoryMeanResidualCm>=0.0&&
        Finite(row.trajectoryMaximumResidualCm)&&
        row.trajectoryMaximumResidualCm>=row.trajectoryMeanResidualCm&&
        Finite(row.nearestObservedOpponentMeters)&&
        row.nearestObservedOpponentMeters>=0.0&&
        !row.officialResultPositionKnown&&!row.gameplayActorModified;
}

inline ReviewSnapshot BuildReviewSnapshot(const Session& session,
    int focusSlot=0) noexcept {
    ReviewSnapshot out;
    if(!ValidSlot(focusSlot)||!session.Sealed()||
       !session.Readout().valid)return out;
    const auto check=VerifyReplaySession(session,0.1);
    if(!check.complete||!check.consistent||!check.digest.valid)return out;
    const auto trajectories=DiagnoseTrajectory(session.Frames());
    const auto insight=MakeInsightDeck(session.Frames(),focusSlot);
    const auto plan=BuildPracticePlan(session,focusSlot);
    if(!trajectories.valid||!insight.valid||!plan.valid)return out;
    const auto& stats=session.Statistics();
    const auto& readout=session.Readout();
    if(!stats.valid||readout.acceptedFrames!=session.Frames().Size())return out;
    out.attempt=readout.attempt;
    out.revision=readout.revision;
    out.observedFrames=session.Frames().Size();
    out.firstSeconds=readout.firstSeconds;
    out.lastSeconds=readout.lastSeconds;
    out.sampledSeconds=stats.sampledSeconds;
    out.insightCount=insight.count;
    out.practiceGoalCount=plan.count;
    out.warnings=check.warnings;
    out.provenanceAudited=true;
    out.sourceContentFingerprinted=check.digest.valid;
    out.samplesImported=session.Imported();
    out.confidence=session.Imported()?ReviewConfidence::ImportedUntrusted:
        stats.sampledSeconds<1.0||out.observedFrames<20?
        ReviewConfidence::ShortSource:
        check.warnings>0||!trajectories.allCarsSufficient?
        ReviewConfidence::LimitedSource:ReviewConfidence::SourceConsistent;
    for(std::size_t slot=0;slot<CarCount;++slot) {
        const auto& sampled=stats.cars[slot];
        const auto& trajectory=trajectories.cars[slot];
        ReviewCarRow row;
        row.valid=true;
        row.slot=static_cast<int>(slot);
        row.observedActor=sampled.actor;
        row.observedFrames=sampled.acceptedFrames;
        row.meanSpeedKmh=sampled.speedKmh.mean;
        row.peakSpeedKmh=sampled.speedKmh.maximum;
        row.distanceMeters=sampled.distanceMeters;
        row.brakeShare=sampled.BrakeShare();
        row.throttleShare=sampled.ThrottleShare();
        row.minimumSampledRoadConfidence=sampled.minimumRoadConfidence;
        row.trajectoryMeanResidualCm=trajectory.meanResidualCm;
        row.trajectoryMaximumResidualCm=trajectory.maximumResidualCm;
        row.nearestObservedOpponentMeters=readout.closestOpponentMeters[slot];
        row.adequateForInterpretation=trajectory.validForFurtherInterpretation&&
            !session.Imported()&&check.allowedForNativeHud;
        if(!ValidReviewCarRow(row))return {};
        out.cars[slot]=row;
    }
    out.valid=true;
    return out;
}

inline bool ValidateReviewSnapshot(const ReviewSnapshot& report) noexcept {
    if(!report.valid||report.attempt==0||report.revision==0||
       report.observedFrames<2||report.observedFrames>MaximumSamples||
       !Finite(report.firstSeconds)||!Finite(report.lastSeconds)||
       report.firstSeconds<=0.0||report.lastSeconds<=report.firstSeconds||
       !Finite(report.sampledSeconds)||report.sampledSeconds<=0.0||
       report.insightCount==0||report.insightCount>MaximumInsights||
       report.practiceGoalCount==0||report.practiceGoalCount>MaximumPracticeGoals||
       !report.provenanceAudited||!report.sourceContentFingerprinted||
       report.nativeEngineOriginProven||report.qualifiesOfficialRaceResult||
       report.controlsLiveRace||report.changesProgressSave)return false;
    for(std::size_t slot=0;slot<CarCount;++slot)
        if(!ValidReviewCarRow(report.cars[slot])||
           report.cars[slot].slot!=static_cast<int>(slot)||
           report.cars[slot].observedFrames!=report.observedFrames)return false;
    return true;
}

struct ReviewSnapshotComparison final {
    bool valid=false;
    int slot=-1;
    bool sourcesIndependent=false;
    bool comparableObservationWindows=false;
    double meanSpeedDeltaKmh=0.0;
    double sampledDistanceDeltaMeters=0.0;
    double brakeShareDelta=0.0;
    double throttleShareDelta=0.0;
    double nearestOpponentGapDeltaMeters=0.0;
    double residualDeltaCm=0.0;
    bool establishesFasterLap=false;
    bool establishesPassingOrder=false;
};

inline ReviewSnapshotComparison CompareReviewSnapshots(
    const ReviewSnapshot& baseline,const ReviewSnapshot& candidate,
    int slot) noexcept {
    ReviewSnapshotComparison out;
    if(!ValidSlot(slot)||!ValidateReviewSnapshot(baseline)||
       !ValidateReviewSnapshot(candidate))return out;
    const auto& a=*baseline.At(slot);
    const auto& b=*candidate.At(slot);
    out.slot=slot;
    out.sourcesIndependent=baseline.attempt!=candidate.attempt||
        baseline.revision!=candidate.revision||
        baseline.firstSeconds!=candidate.firstSeconds;
    out.comparableObservationWindows=
        std::abs(baseline.sampledSeconds-candidate.sampledSeconds)<=
        std::max(0.2,baseline.sampledSeconds*0.10);
    out.meanSpeedDeltaKmh=b.meanSpeedKmh-a.meanSpeedKmh;
    out.sampledDistanceDeltaMeters=b.distanceMeters-a.distanceMeters;
    out.brakeShareDelta=b.brakeShare-a.brakeShare;
    out.throttleShareDelta=b.throttleShare-a.throttleShare;
    out.nearestOpponentGapDeltaMeters=b.nearestObservedOpponentMeters-
        a.nearestObservedOpponentMeters;
    out.residualDeltaCm=b.trajectoryMeanResidualCm-a.trajectoryMeanResidualCm;
    out.valid=Finite(out.meanSpeedDeltaKmh)&&
        Finite(out.sampledDistanceDeltaMeters)&&
        Finite(out.brakeShareDelta)&&Finite(out.throttleShareDelta)&&
        Finite(out.nearestOpponentGapDeltaMeters)&&
        Finite(out.residualDeltaCm);
    return out;
}

} // namespace latebrake::studio
