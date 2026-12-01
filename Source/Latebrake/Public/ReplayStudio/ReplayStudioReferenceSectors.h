#pragma once
#include "ReplayStudio/ReplayStudioCourse.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

// Geometric reference-sector crossings from a fully recorded six-car
// timeline. These are NOT Unreal overlap events, cannot award checkpoints,
// and deliberately suppress crossings where provenance or reference-road
// continuity is ambiguous.
inline constexpr std::size_t ReferenceSectorCount=4;
inline constexpr std::size_t MaximumReferencePassages=64;
inline constexpr double ReferenceSectorHalfRoadToleranceCm=750.0;
inline constexpr double ReferenceSectorResidualMeters=2.0;

enum class ReferenceSectorIssue : std::uint8_t {
    None, InvalidSource, NoReferenceRoad, AmbiguousDirection,
    UnsupportedJump, InsufficientCoverage, InterpolationUnavailable,
    TooManyPassages
};

struct ReferenceSectorPassage final {
    bool valid=false;
    int sector=-1;
    std::uint64_t sourceFrameBefore=0;
    std::uint64_t sourceFrameAfter=0;
    double approximatelyAtSeconds=0.0;
    double observedSpeedKmh=0.0;
    double observedBrake=0.0;
    double geometricProgressMeters=0.0;
    double offsetCm=0.0;
    unsigned approximateCircuitCycle=0;
    bool officialGateAccepted=false;
    bool officialSectorTimeKnown=false;
};

struct ReferenceSectorJournal final {
    bool valid=false;
    int focus=-1;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::size_t samples=0;
    std::size_t passages=0;
    std::size_t onReferenceRoad=0;
    std::uint64_t ignoredDiscontinuities=0;
    std::uint64_t reverseSegments=0;
    std::uint64_t undercoveredSamples=0;
    ReferenceSectorIssue lastIssue=ReferenceSectorIssue::None;
    std::array<ReferenceSectorPassage,MaximumReferencePassages> crossings{};
    bool grantsOfficialProgress=false;
    bool reportsOfficialLap=false;
};

inline bool ValidSectorReferenceProjection(CourseProjection p) noexcept {
    return p.valid && p.onReferenceRoad &&
        p.distanceToCenterlineCm<=ReferenceSectorHalfRoadToleranceCm &&
        Finite(p.approximateProgressMeters) &&
        p.approximateProgressMeters>=0.0 &&
        p.approximateProgressMeters<=ReferenceCircuitLengthMeters()+1e-6;
}

inline double WrappedReferenceMotion(double from,double to,
    double lapMeters) noexcept {
    if(!Finite(from)||!Finite(to)||!Finite(lapMeters)||
       lapMeters<=0.0)return std::numeric_limits<double>::quiet_NaN();
    double delta=to-from;
    if(delta>lapMeters*0.5)delta-=lapMeters;
    if(delta<-lapMeters*0.5)delta+=lapMeters;
    return delta;
}

inline ReferenceSectorJournal BuildReferenceSectorJournal(
    const Timeline& timeline,int focus,TimeRange range={},
    bool restricted=false) noexcept {
    ReferenceSectorJournal journal;
    if(!timeline.HasPlayback()||!ValidSlot(focus)||
       (restricted&&!range.Valid()))return journal;
    if(!restricted)range=timeline.Range();
    const auto overlap=Intersect(range,timeline.Range());
    if(!overlap)return journal;
    journal.attempt=timeline.First()->attempt;
    journal.revision=timeline.First()->revision;
    journal.focus=focus;
    const double lapLength=ReferenceCircuitLengthMeters();
    const double sectorLength=lapLength/static_cast<double>(ReferenceSectorCount);
    const Frame* prior=nullptr;
    CourseProjection priorProjection{};
    double unwrapped=0.0;
    std::uint64_t lastFrame=0;
    for(std::size_t i=0;i<timeline.Size();++i) {
        const Frame* current=timeline.At(i);
        if(!current)return {};
        if(!overlap->Contains(current->activeSeconds)) {
            prior=nullptr;continue;
        }
        ++journal.samples;
        const auto& car=current->cars[static_cast<std::size_t>(focus)];
        const auto projected=ProjectReferenceCourse(car.position);
        if(!ValidSectorReferenceProjection(projected)) {
            ++journal.undercoveredSamples;
            journal.lastIssue=ReferenceSectorIssue::NoReferenceRoad;
            prior=nullptr;continue;
        }
        ++journal.onReferenceRoad;
        if(!prior) {
            unwrapped=projected.approximateProgressMeters;
            prior=current;
            priorProjection=projected;
            lastFrame=current->sourceFrame;
            continue;
        }
        const auto reject=ValidateTransition(*prior,*current);
        if(reject!=Reject::None)return {};
        const double dt=current->activeSeconds-prior->activeSeconds;
        const double delta=WrappedReferenceMotion(
            priorProjection.approximateProgressMeters,
            projected.approximateProgressMeters,lapLength);
        if(!Finite(delta))return {};
        const double motionBound=dt*std::max(Length(car.velocity),
            Length(prior->cars[static_cast<std::size_t>(focus)].velocity))/100.0+
            ReferenceSectorResidualMeters;
        if(std::abs(delta)>motionBound||
           current->sourceFrame-lastFrame>1) {
            ++journal.ignoredDiscontinuities;
            journal.lastIssue=ReferenceSectorIssue::UnsupportedJump;
            unwrapped=projected.approximateProgressMeters;
            prior=current;
            priorProjection=projected;
            lastFrame=current->sourceFrame;
            continue;
        }
        if(delta<0) {
            ++journal.reverseSegments;
            journal.lastIssue=ReferenceSectorIssue::AmbiguousDirection;
        }
        if(delta>1e-8) {
            const double next=unwrapped+delta;
            const double oldCrossing=std::floor(unwrapped/sectorLength);
            const double newCrossing=std::floor(next/sectorLength);
            // No fabricated multiple sectors from one source interval:
            // only one boundary may be crossed between consecutive frames.
            if(newCrossing-oldCrossing>1.0) {
                ++journal.ignoredDiscontinuities;
                journal.lastIssue=ReferenceSectorIssue::UnsupportedJump;
            } else if(newCrossing>oldCrossing) {
                const double boundary=newCrossing*sectorLength;
                const double fraction=(boundary-unwrapped)/delta;
                if(!Finite(fraction)||fraction<0.0||fraction>1.0) {
                    ++journal.ignoredDiscontinuities;
                    journal.lastIssue=ReferenceSectorIssue::InterpolationUnavailable;
                } else if(journal.passages>=MaximumReferencePassages) {
                    journal.lastIssue=ReferenceSectorIssue::TooManyPassages;
                    return journal;
                } else {
                    const int sector=static_cast<int>(
                        static_cast<std::uint64_t>(newCrossing)%ReferenceSectorCount);
                    auto& passage=journal.crossings[journal.passages++];
                    passage.valid=true;
                    passage.sector=sector;
                    passage.sourceFrameBefore=prior->sourceFrame;
                    passage.sourceFrameAfter=current->sourceFrame;
                    passage.approximatelyAtSeconds=prior->activeSeconds+fraction*dt;
                    passage.observedSpeedKmh=SpeedKmh(Length(car.velocity));
                    passage.observedBrake=car.brake;
                    passage.geometricProgressMeters=boundary;
                    passage.offsetCm=projected.distanceToCenterlineCm;
                    passage.approximateCircuitCycle=
                        static_cast<unsigned>(std::floor(std::max(0.0,boundary)/lapLength));
                }
            }
            unwrapped=next;
        } else {
            unwrapped+=delta;
        }
        prior=current;
        priorProjection=projected;
        lastFrame=current->sourceFrame;
    }
    journal.valid=journal.samples>=2 && journal.onReferenceRoad>=2;
    return journal;
}

struct ReferenceSectorPairComparison final {
    bool valid=false;
    int sector=-1;
    double firstObservedClock=0.0;
    double secondObservedClock=0.0;
    double geometricTimingDifference=0.0;
    double speedDifferenceKmh=0.0;
    double brakingDifference=0.0;
    bool elapsedOfficialSectorDelta=false;
};

inline ReferenceSectorPairComparison CompareReferencePassages(
    const ReferenceSectorPassage& first,
    const ReferenceSectorPassage& second) noexcept {
    ReferenceSectorPairComparison out;
    if(!first.valid||!second.valid||first.sector!=second.sector||
       first.officialGateAccepted||second.officialGateAccepted||
       !Finite(first.approximatelyAtSeconds)||
       !Finite(second.approximatelyAtSeconds))return out;
    out.valid=true;
    out.sector=first.sector;
    out.firstObservedClock=first.approximatelyAtSeconds;
    out.secondObservedClock=second.approximatelyAtSeconds;
    out.geometricTimingDifference=second.approximatelyAtSeconds-
        first.approximatelyAtSeconds;
    out.speedDifferenceKmh=second.observedSpeedKmh-first.observedSpeedKmh;
    out.brakingDifference=second.observedBrake-first.observedBrake;
    return out;
}

} // namespace latebrake::studio
