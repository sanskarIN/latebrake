#pragma once
#include "ReplayStudio/ReplayStudioCourse.h"
#include "ReplayStudio/ReplayStudioStatistics.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

inline constexpr std::size_t ProgressBinsPerSegment=12;
inline constexpr std::size_t ProgressBins=4*ProgressBinsPerSegment;

struct ProgressCell final {
    std::uint64_t samples=0;
    std::uint64_t continuousIntervals=0;
    double observedSeconds=0.0;
    double observedDistanceMeters=0.0;
    double brakingSeconds=0.0;
    double highSteeringSeconds=0.0;
    double minimumRoadConfidence=1.0;
    StreamingMoments speedKmh{};
    StreamingMoments brakeInput{};
    StreamingMoments steeringMagnitude{};
    double meanSpeedKmh() const noexcept {return speedKmh.mean;}
    double brakingShare() const noexcept {
        return observedSeconds>0.0?Clamp01(brakingSeconds/observedSeconds):0.0;
    }
    bool Adequate() const noexcept {
        return samples>=3&&continuousIntervals>=2&&observedSeconds>=0.05;
    }
};

struct ProgressGrid final {
    bool valid=false;
    int slot=-1;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::uint64_t actor=0;
    std::uint64_t observedFrames=0;
    std::uint64_t observedIntervals=0;
    std::uint64_t omittedBoundaryIntervals=0;
    std::uint64_t offReferenceSamples=0;
    double retainedSeconds=0.0;
    double retainedDistanceMeters=0.0;
    std::size_t coveredCells=0;
    std::size_t qualifiedCells=0;
    std::array<ProgressCell,ProgressBins> cells{};
    bool grantsGateCredit=false;
    bool officialLapTimeKnown=false;
};

inline std::size_t ProgressCellIndex(CourseProjection projection) noexcept {
    if(!projection.valid||projection.segment<0||projection.segment>=4||
       !Finite(projection.alongFraction))return ProgressBins;
    const auto fraction=Clamp01(projection.alongFraction);
    const std::size_t bin=std::min(ProgressBinsPerSegment-1,
        static_cast<std::size_t>(fraction*ProgressBinsPerSegment));
    return static_cast<std::size_t>(projection.segment)*ProgressBinsPerSegment+bin;
}

inline ProgressGrid AnalyzeProgressGrid(const Timeline& timeline,int slot,
    TimeRange range={},bool filter=false,
    double minimumConfidence=0.82) noexcept {
    ProgressGrid result;
    if(!ValidSlot(slot)||timeline.Size()<2||(filter&&!range.Valid())||
       !Finite(minimumConfidence)||minimumConfidence<0.8||
       minimumConfidence>1.0)return result;
    result.slot=slot;
    result.attempt=timeline.First()->attempt;
    result.revision=timeline.First()->revision;
    result.actor=timeline.First()->cars[static_cast<std::size_t>(slot)].actor;
    const Frame* previous=nullptr;
    std::size_t previousCell=ProgressBins;
    for(std::size_t i=0;i<timeline.Size();++i) {
        const Frame* frame=timeline.At(i);
        if(!frame||ValidateFrame(*frame)!=Reject::None)return {};
        if(filter&&!range.Contains(frame->activeSeconds)) {
            previous=nullptr;previousCell=ProgressBins;continue;
        }
        const auto& car=frame->cars[static_cast<std::size_t>(slot)];
        if(car.actor!=result.actor||frame->attempt!=result.attempt||
           frame->revision!=result.revision)return {};
        const auto projected=ProjectReferenceCourse(car.position);
        if(!projected.valid)return {};
        const bool onRoad=projected.onReferenceRoad&&
            car.roadConfidence>=minimumConfidence;
        const std::size_t cell=onRoad?ProgressCellIndex(projected):ProgressBins;
        ++result.observedFrames;
        if(!onRoad){
            ++result.offReferenceSamples;
            previous=nullptr;previousCell=ProgressBins;
            continue;
        }
        if(cell>=ProgressBins)return {};
        auto& current=result.cells[cell];
        ++current.samples;
        current.minimumRoadConfidence=std::min(current.minimumRoadConfidence,
            car.roadConfidence);
        if(!current.speedKmh.Push(SpeedKmh(Length(car.velocity)))||
           !current.brakeInput.Push(car.brake)||
           !current.steeringMagnitude.Push(std::abs(car.steering)))return {};
        if(previous) {
            if(ValidateTransition(*previous,*frame)!=Reject::None)return {};
            if(previousCell==cell) {
                const double dt=frame->activeSeconds-previous->activeSeconds;
                const double path=Distance(car.position,
                    previous->cars[static_cast<std::size_t>(slot)].position)/100.0;
                ++current.continuousIntervals;
                ++result.observedIntervals;
                current.observedSeconds+=dt;
                current.observedDistanceMeters+=path;
                result.retainedSeconds+=dt;
                result.retainedDistanceMeters+=path;
                if(car.brake>=0.25)current.brakingSeconds+=dt;
                if(std::abs(car.steering)>=0.7)current.highSteeringSeconds+=dt;
            }else ++result.omittedBoundaryIntervals;
        }
        previous=frame;
        previousCell=cell;
    }
    for(const auto& cell:result.cells) {
        if(cell.samples)++result.coveredCells;
        if(cell.Adequate())++result.qualifiedCells;
    }
    result.valid=result.observedFrames>=2&&result.coveredCells>0&&
        Finite(result.retainedSeconds)&&Finite(result.retainedDistanceMeters);
    return result;
}

struct ProgressCellDelta final {
    bool valid=false;
    std::size_t index=0;
    double speedDifferenceKmh=0.0;
    double brakingShareDifference=0.0;
    double steeringDifference=0.0;
    double observedSecondsDifference=0.0;
    std::uint64_t baselineObservations=0;
    std::uint64_t candidateObservations=0;
    bool officialSectorDelta=false;
};

struct ProgressGridDifference final {
    bool valid=false;
    std::size_t comparableCells=0;
    std::size_t insufficientCells=0;
    int greatestObservedSlowdownCell=-1;
    double greatestObservedSlowdownKmh=0.0;
    double averageSpeedDeltaKmh=0.0;
    double meanBrakingShareDelta=0.0;
    std::array<ProgressCellDelta,ProgressBins> cells{};
    bool establishesLapPerformance=false;
};

inline ProgressGridDifference CompareProgressGrids(const ProgressGrid& baseline,
    const ProgressGrid& candidate) noexcept {
    ProgressGridDifference result;
    if(!baseline.valid||!candidate.valid||baseline.slot!=candidate.slot)return result;
    double speedSum=0.0;
    double brakingSum=0.0;
    for(std::size_t i=0;i<ProgressBins;++i) {
        const auto& a=baseline.cells[i];
        const auto& b=candidate.cells[i];
        if(!a.Adequate()||!b.Adequate()) {
            if(a.samples||b.samples)++result.insufficientCells;
            continue;
        }
        ProgressCellDelta row;
        row.valid=true;
        row.index=i;
        row.speedDifferenceKmh=b.meanSpeedKmh()-a.meanSpeedKmh();
        row.brakingShareDifference=b.brakingShare()-a.brakingShare();
        row.steeringDifference=b.steeringMagnitude.mean-a.steeringMagnitude.mean;
        row.observedSecondsDifference=b.observedSeconds-a.observedSeconds;
        row.baselineObservations=a.samples;
        row.candidateObservations=b.samples;
        if(!Finite(row.speedDifferenceKmh)||
           !Finite(row.brakingShareDifference)||
           !Finite(row.steeringDifference)||
           !Finite(row.observedSecondsDifference))return {};
        result.cells[i]=row;
        ++result.comparableCells;
        speedSum+=row.speedDifferenceKmh;
        brakingSum+=row.brakingShareDifference;
        if(result.greatestObservedSlowdownCell<0||
           row.speedDifferenceKmh<result.greatestObservedSlowdownKmh) {
            result.greatestObservedSlowdownCell=static_cast<int>(i);
            result.greatestObservedSlowdownKmh=row.speedDifferenceKmh;
        }
    }
    if(result.comparableCells==0)return result;
    const double n=static_cast<double>(result.comparableCells);
    result.averageSpeedDeltaKmh=speedSum/n;
    result.meanBrakingShareDelta=brakingSum/n;
    result.valid=Finite(result.averageSpeedDeltaKmh)&&
        Finite(result.meanBrakingShareDelta);
    return result;
}

inline bool ProgressGridSelfConsistent(const ProgressGrid& grid) noexcept {
    if(!grid.valid||!ValidSlot(grid.slot)||grid.attempt==0)return false;
    double seconds=0.0,distance=0.0;
    std::uint64_t observations=0;
    std::uint64_t intervals=0;
    std::size_t qualified=0,covered=0;
    for(const auto& cell:grid.cells) {
        observations+=cell.samples;
        intervals+=cell.continuousIntervals;
        seconds+=cell.observedSeconds;
        distance+=cell.observedDistanceMeters;
        if(cell.Adequate())++qualified;
        if(cell.samples)++covered;
        if(cell.brakingSeconds>cell.observedSeconds+1e-8||
           cell.highSteeringSeconds>cell.observedSeconds+1e-8)return false;
    }
    return covered==grid.coveredCells&&qualified==grid.qualifiedCells&&
        observations+grid.offReferenceSamples==grid.observedFrames&&
        intervals==grid.observedIntervals&&
        std::abs(seconds-grid.retainedSeconds)<1e-5&&
        std::abs(distance-grid.retainedDistanceMeters)<1e-5&&
        !grid.grantsGateCredit&&!grid.officialLapTimeKnown;
}

} // namespace latebrake::studio
