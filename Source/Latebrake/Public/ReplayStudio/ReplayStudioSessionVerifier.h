#pragma once
#include "ReplayStudio/ReplayStudioSession.h"
#include "ReplayStudio/ReplayStudioDigest.h"
#include "ReplayStudio/ReplayStudioFrameAudit.h"
#include "ReplayStudio/ReplayStudioQuantiles.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::studio {

inline constexpr std::size_t VerificationIssueCapacity=48;
enum class VerificationConcern : std::uint8_t {
    UnsealedSession, MissingSource, SessionIdentity,
    FrameClock, FrameTransition, SourceGap, UnsupportedQuality,
    StatisticsMismatch, TrafficMismatch, EventMismatch,
    StaleReadout, InvalidEditingState, FingerprintFailure,
    InsufficientCoverage, ImportedData, Unknown
};
inline const char* VerificationConcernName(VerificationConcern c) noexcept {
    switch(c) {
    case VerificationConcern::UnsealedSession:return "unsealed-session";
    case VerificationConcern::MissingSource:return "missing-source";
    case VerificationConcern::SessionIdentity:return "session-identity";
    case VerificationConcern::FrameClock:return "frame-clock";
    case VerificationConcern::FrameTransition:return "frame-transition";
    case VerificationConcern::SourceGap:return "source-gap";
    case VerificationConcern::UnsupportedQuality:return "quality-unavailable";
    case VerificationConcern::StatisticsMismatch:return "statistics-mismatch";
    case VerificationConcern::TrafficMismatch:return "traffic-mismatch";
    case VerificationConcern::EventMismatch:return "events-mismatch";
    case VerificationConcern::StaleReadout:return "stale-readout";
    case VerificationConcern::InvalidEditingState:return "invalid-editing-state";
    case VerificationConcern::FingerprintFailure:return "digest-unavailable";
    case VerificationConcern::InsufficientCoverage:return "insufficient-coverage";
    case VerificationConcern::ImportedData:return "imported-data";
    case VerificationConcern::Unknown:return "unknown";
    }
    return "invalid";
}

enum class VerificationSeverity : std::uint8_t {
    Information, Warning, Error, Fatal
};

struct VerificationIssue final {
    bool valid=false;
    VerificationConcern concern=VerificationConcern::Unknown;
    VerificationSeverity severity=VerificationSeverity::Warning;
    std::uint64_t sourceFrame=0;
    double sourceSeconds=0.0;
    bool modifiesOriginalSource=false;
};

struct SessionVerification final {
    bool complete=false;
    bool consistent=false;
    bool exportReady=false;
    bool allowedForNativeHud=false;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::size_t frames=0;
    std::uint64_t sourceGaps=0;
    std::size_t issues=0;
    std::size_t warnings=0;
    std::size_t errors=0;
    std::size_t fatals=0;
    std::size_t omittedIssues=0;
    std::array<VerificationIssue,VerificationIssueCapacity> findings{};
    TimelineFingerprint digest{};
    bool readOnly=true;
    bool provesUnrealOrigin=false;
    bool approvesOfficialRace=false;
    const VerificationIssue* At(std::size_t index) const noexcept {
        return index<issues?&findings[index]:nullptr;
    }
};

inline SessionVerification VerifyReplaySession(const Session& session,
    double minimumCoverageSeconds=0.30) noexcept {
    SessionVerification result;
    const auto issue=[&](VerificationConcern type,VerificationSeverity severity,
        const Frame* frame=nullptr) noexcept {
        VerificationIssue row;
        row.valid=true;
        row.concern=type;
        row.severity=severity;
        if(frame){row.sourceFrame=frame->sourceFrame;row.sourceSeconds=frame->activeSeconds;}
        if(result.issues<VerificationIssueCapacity)
            result.findings[result.issues++]=row;
        else ++result.omittedIssues;
        switch(severity) {
        case VerificationSeverity::Information:break;
        case VerificationSeverity::Warning:++result.warnings;break;
        case VerificationSeverity::Error:++result.errors;break;
        case VerificationSeverity::Fatal:++result.fatals;break;
        }
    };
    if(!Finite(minimumCoverageSeconds)||minimumCoverageSeconds<0.05||
       minimumCoverageSeconds>10.0) {
        issue(VerificationConcern::UnsupportedQuality,VerificationSeverity::Fatal);
        return result;
    }
    const Timeline& timeline=session.Frames();
    if(!session.Sealed()) {
        issue(VerificationConcern::UnsealedSession,VerificationSeverity::Fatal);
        return result;
    }
    if(!timeline.HasPlayback()) {
        issue(VerificationConcern::MissingSource,VerificationSeverity::Fatal);
        return result;
    }
    const auto& view=session.Readout();
    result.attempt=timeline.First()->attempt;
    result.revision=timeline.First()->revision;
    result.frames=timeline.Size();
    if(session.Imported()||view.imported)
        issue(VerificationConcern::ImportedData,VerificationSeverity::Information);
    if(!view.valid||view.attempt!=result.attempt||
       view.revision!=result.revision||view.acceptedFrames!=timeline.Size())
        issue(VerificationConcern::SessionIdentity,VerificationSeverity::Fatal);
    if(std::abs(view.firstSeconds-timeline.First()->activeSeconds)>TimeEpsilon||
       std::abs(view.lastSeconds-timeline.Last()->activeSeconds)>TimeEpsilon)
        issue(VerificationConcern::FrameClock,VerificationSeverity::Fatal);
    const auto audit=AuditTimeline(timeline);
    if(!audit.valid) {
        issue(VerificationConcern::FrameTransition,VerificationSeverity::Fatal);
        return result;
    }
    result.sourceGaps=audit.skippedSourceFrames;
    if(audit.skippedSourceFrames>0)
        issue(VerificationConcern::SourceGap,VerificationSeverity::Warning);
    if(view.sourceFrameGaps!=session.Quality().frameGaps||
       !session.Quality().valid||session.Readout().quality!=session.Quality().grade)
        issue(VerificationConcern::UnsupportedQuality,VerificationSeverity::Error);
    if(!session.Statistics().valid||
       session.Statistics().acceptedFrames!=timeline.Size()||
       session.Statistics().attempt!=view.attempt)
        issue(VerificationConcern::StatisticsMismatch,VerificationSeverity::Error);
    if(!session.Traffic().valid)
        issue(VerificationConcern::TrafficMismatch,VerificationSeverity::Error);
    if(view.eventCount!=session.Events().Size())
        issue(VerificationConcern::EventMismatch,VerificationSeverity::Error);
    for(std::size_t slot=0;slot<CarCount;++slot) {
        const auto& stats=session.Statistics().cars[slot];
        const auto focus=FocusTraffic(session.Traffic(),static_cast<int>(slot));
        if(!stats.valid||!focus.valid||
           std::abs(stats.speedKmh.mean-view.sampledSpeedKmh[slot])>1e-7||
           std::abs(stats.brakingSeconds-view.brakingSeconds[slot])>1e-7||
           std::abs(stats.distanceMeters-view.sampledDistanceMeters[slot])>1e-7) {
            issue(VerificationConcern::StatisticsMismatch,VerificationSeverity::Error);
        }
        if(!focus.valid||
           std::abs(focus.nearestGapCm/100.0-
               view.closestOpponentMeters[slot])>1e-7)
            issue(VerificationConcern::TrafficMismatch,VerificationSeverity::Error);
    }
    const auto& editing=session.Clips().Read();
    if(!ValidClipSequence(editing,timeline))
        issue(VerificationConcern::InvalidEditingState,VerificationSeverity::Error);
    result.digest=FingerprintTimeline(timeline);
    if(!result.digest.valid)
        issue(VerificationConcern::FingerprintFailure,VerificationSeverity::Fatal);
    const double duration=timeline.Last()->activeSeconds-
        timeline.First()->activeSeconds;
    if(duration<minimumCoverageSeconds||timeline.Size()<10)
        issue(VerificationConcern::InsufficientCoverage,VerificationSeverity::Warning);
    if(view.grantsRecord||view.changesOfficialTiming||view.changesAwards||
       view.changesProgressSave||view.givesDrivingInput)
        issue(VerificationConcern::StaleReadout,VerificationSeverity::Fatal);
    result.complete=true;
    result.consistent=result.errors==0&&result.fatals==0;
    result.exportReady=result.consistent&&result.digest.valid;
    result.allowedForNativeHud=result.exportReady&&!session.Imported()&&
        !view.imported&&duration>=minimumCoverageSeconds&&
        timeline.Size()>=10;
    return result;
}

inline bool VerificationConsistent(const SessionVerification& report) noexcept {
    if(!report.complete||!report.consistent||report.errors||report.fatals||
       !report.digest.valid||!report.readOnly||report.provesUnrealOrigin||
       report.approvesOfficialRace)return false;
    if(report.issues>VerificationIssueCapacity)return false;
    for(std::size_t i=0;i<report.issues;++i) {
        const auto& issue=report.findings[i];
        if(!issue.valid||issue.modifiesOriginalSource)return false;
    }
    return true;
}

} // namespace latebrake::studio
