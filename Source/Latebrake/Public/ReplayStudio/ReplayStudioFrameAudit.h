#pragma once
#include "ReplayStudio/ReplayStudioTimeline.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

// Evidence screening, not an alternative six-car admission path.  A source
// frame is only ever accepted by Timeline after the actual engine capture.
// These diagnostics can never waive that validation or confer race authority.
enum class AuditConcern : std::uint8_t {
    None, MissingChassis, ActorCollision, ClockFault, SourceFault,
    ContextMismatch, ExcessiveMotion, SourceGap, PrecisionLoss
};

struct AuditTransition final {
    bool valid=false;
    Reject rejection=Reject::InvalidFrame;
    AuditConcern concern=AuditConcern::SourceFault;
    std::uint64_t sourceFrame=0;
    double seconds=0.0;
    double wallDelta=0.0;
    std::uint64_t sourceFramesPassed=0;
    std::array<double,CarCount> speedKmh{};
    std::array<double,CarCount> translationCm{};
    std::array<double,CarCount> velocityDisplacementCm{};
    std::array<double,CarCount> residualCm{};
    std::array<double,CarCount> headingRateRadPerSecond{};
    double maximumMotionResidualCm=0.0;
    double meanMotionResidualCm=0.0;
    double maximumHeadingRateRadPerSecond=0.0;
    double lowestRoadConfidence=1.0;
    bool sameRoster=false;
    bool continuousClock=false;
    bool directSuccessor=false;
    bool sourceAuthority=false;
};

inline AuditConcern ClassifyAuditReject(Reject reason) noexcept {
    switch(reason) {
    case Reject::None: return AuditConcern::None;
    case Reject::InvalidChassis:
    case Reject::IncompleteEvidence: return AuditConcern::MissingChassis;
    case Reject::DuplicateActor:
    case Reject::RosterMismatch: return AuditConcern::ActorCollision;
    case Reject::NonMonotonicClock: return AuditConcern::ClockFault;
    case Reject::ForeignAttempt:
    case Reject::ForeignRevision: return AuditConcern::ContextMismatch;
    case Reject::SequenceRollback:
    case Reject::SourceGap: return AuditConcern::SourceGap;
    case Reject::ImpossibleMotion: return AuditConcern::ExcessiveMotion;
    default: return AuditConcern::SourceFault;
    }
}

inline AuditTransition AuditFrameTransition(const Frame& before,
    const Frame& after) noexcept {
    AuditTransition out;
    out.sourceFrame=after.sourceFrame;
    out.seconds=after.activeSeconds;
    out.rejection=ValidateFrame(after);
    if(out.rejection==Reject::None)out.rejection=ValidateFrame(before);
    if(out.rejection==Reject::None)
        out.rejection=ValidateTransition(before,after);
    out.concern=ClassifyAuditReject(out.rejection);
    out.valid=out.rejection==Reject::None;
    if(!out.valid)return out;
    out.wallDelta=after.activeSeconds-before.activeSeconds;
    out.sourceFramesPassed=after.sourceFrame-before.sourceFrame;
    out.sameRoster=SameRoster(before,after);
    out.continuousClock=out.wallDelta<=MaximumDeltaSeconds;
    out.directSuccessor=out.sourceFramesPassed==1;
    for(std::size_t i=0;i<CarCount;++i) {
        const auto& a=before.cars[i];
        const auto& b=after.cars[i];
        const Point displaced=b.position-a.position;
        const Point meanVelocity=(a.velocity+b.velocity)*0.5;
        const Point expected=meanVelocity*out.wallDelta;
        const double residual=Distance(displaced,expected);
        out.speedKmh[i]=SpeedKmh(Length(b.velocity));
        out.translationCm[i]=Length(displaced);
        out.velocityDisplacementCm[i]=Length(expected);
        out.residualCm[i]=residual;
        out.headingRateRadPerSecond[i]=
            std::abs(WrapAngle(b.headingRadians-a.headingRadians))/out.wallDelta;
        out.lowestRoadConfidence=std::min(out.lowestRoadConfidence,
            std::min(a.roadConfidence,b.roadConfidence));
        out.maximumMotionResidualCm=std::max(out.maximumMotionResidualCm,residual);
        out.meanMotionResidualCm+=residual/static_cast<double>(CarCount);
        out.maximumHeadingRateRadPerSecond=std::max(
            out.maximumHeadingRateRadPerSecond,out.headingRateRadPerSecond[i]);
    }
    if(!Finite(out.maximumMotionResidualCm) ||
       !Finite(out.maximumHeadingRateRadPerSecond) ||
       out.maximumMotionResidualCm>PositionErrorMarginCm+MaximumSpeedCmps*MaximumDeltaSeconds*2.0) {
        out.concern=AuditConcern::PrecisionLoss;
    }
    return out;
}

inline constexpr std::size_t AuditConcernCount=9;
inline constexpr std::size_t AuditRetainedExamples=24;
struct AuditIncident final {
    std::uint64_t sourceFrame=0;
    double seconds=0.0;
    AuditConcern concern=AuditConcern::None;
    double residualCm=0.0;
};

struct AuditLedger final {
    bool valid=false;
    bool readOnly=true;
    bool hasGameplayAuthority=false;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::uint64_t checked=0;
    std::uint64_t transitions=0;
    std::uint64_t directSuccessors=0;
    std::uint64_t skippedSourceFrames=0;
    double firstClock=0.0;
    double lastClock=0.0;
    double peakResidualCm=0.0;
    double meanResidualCm=0.0;
    double peakHeadingRate=0.0;
    double minimumRoadConfidence=1.0;
    std::array<std::uint64_t,AuditConcernCount> concerns{};
    std::array<AuditIncident,AuditRetainedExamples> incidents{};
    std::size_t incidentCount=0;
    bool evidenceWasComplete=false;
};

inline AuditLedger AuditTimeline(const Timeline& timeline) noexcept {
    AuditLedger out;
    if(!timeline.HasPlayback())return out;
    out.attempt=timeline.First()->attempt;
    out.revision=timeline.First()->revision;
    out.firstClock=timeline.First()->activeSeconds;
    out.lastClock=timeline.Last()->activeSeconds;
    out.minimumRoadConfidence=1.0;
    out.checked=timeline.Size();
    for(std::size_t i=0;i<timeline.Size();++i) {
        const auto* current=timeline.At(i);
        if(!current)return {};
        const Reject own=ValidateFrame(*current);
        if(own!=Reject::None) {
            const auto concern=ClassifyAuditReject(own);
            ++out.concerns[static_cast<std::size_t>(concern)];
            if(out.incidentCount<out.incidents.size())
                out.incidents[out.incidentCount++]={current->sourceFrame,
                    current->activeSeconds,concern,0.0};
            return out;
        }
        for(const auto& car:current->cars)
            out.minimumRoadConfidence=std::min(out.minimumRoadConfidence,
                car.roadConfidence);
        if(i==0)continue;
        const auto* previous=timeline.At(i-1);
        const auto transition=AuditFrameTransition(*previous,*current);
        ++out.transitions;
        if(!transition.valid) {
            const auto concern=ClassifyAuditReject(transition.rejection);
            ++out.concerns[static_cast<std::size_t>(concern)];
            if(out.incidentCount<out.incidents.size())
                out.incidents[out.incidentCount++]={current->sourceFrame,
                    current->activeSeconds,concern,0.0};
            return out;
        }
        if(transition.directSuccessor)++out.directSuccessors;
        else out.skippedSourceFrames+=transition.sourceFramesPassed-1;
        out.peakResidualCm=std::max(out.peakResidualCm,
            transition.maximumMotionResidualCm);
        out.meanResidualCm+=transition.meanMotionResidualCm;
        out.peakHeadingRate=std::max(out.peakHeadingRate,
            transition.maximumHeadingRateRadPerSecond);
        if(transition.concern==AuditConcern::PrecisionLoss) {
            ++out.concerns[static_cast<std::size_t>(transition.concern)];
            if(out.incidentCount<out.incidents.size())
                out.incidents[out.incidentCount++]={current->sourceFrame,
                    current->activeSeconds,transition.concern,
                    transition.maximumMotionResidualCm};
        }
    }
    if(out.transitions>0)
        out.meanResidualCm/=static_cast<double>(out.transitions);
    out.valid=out.transitions+1==out.checked &&
        Finite(out.meanResidualCm) && Finite(out.peakHeadingRate);
    out.evidenceWasComplete=out.valid && out.skippedSourceFrames==0 &&
        out.incidentCount==0;
    return out;
}

} // namespace latebrake::studio
