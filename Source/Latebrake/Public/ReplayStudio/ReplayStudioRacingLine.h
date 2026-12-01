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

inline constexpr std::size_t RacingLineSamplesPerSegment=24;
inline constexpr std::size_t RacingLineCells=4*RacingLineSamplesPerSegment;

struct LineCell final {
    std::uint64_t observations=0;
    StreamingMoments lateralCm{};
    StreamingMoments speedKmh{};
    StreamingMoments brake{};
    StreamingMoments steering{};
    double minimumRoadConfidence=1.0;
    double firstSeconds=0.0;
    double lastSeconds=0.0;
    bool enoughForVariance=false;
    bool officialLapVerified=false;
    double CoverageFraction() const noexcept {
        return observations>=4?1.0:
            std::min(1.0,static_cast<double>(observations)/4.0);
    }
};

struct LineProfile final {
    bool valid=false;
    int slot=-1;
    std::uint64_t actor=0;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::uint64_t sourceSamples=0;
    std::uint64_t onReferenceRoad=0;
    std::uint64_t outsideReferenceRoad=0;
    std::size_t populatedCells=0;
    std::size_t supportedCells=0;
    std::array<LineCell,RacingLineCells> cells{};
    bool changesOfficialLine=false;
};

struct LineOverlayPoint final {
    bool valid=false;
    std::uint64_t samples=0;
    int segment=-1;
    double segmentFraction=0.0;
    Point meanPosition{};
    double meanSpeedKmh=0.0;
    double lateralSpreadCm=0.0;
    double averageBrake=0.0;
    bool derivedFromActualPositions=true;
    bool checkedCameraOcclusion=false;
};

inline std::size_t RacingLineIndex(const CourseProjection& projected) noexcept {
    if(!projected.valid||projected.segment<0||projected.segment>=4||
       !Finite(projected.alongFraction))return RacingLineCells;
    const double fraction=Clamp01(projected.alongFraction);
    const auto bucket=std::min(RacingLineSamplesPerSegment-1,
        static_cast<std::size_t>(fraction*RacingLineSamplesPerSegment));
    return static_cast<std::size_t>(projected.segment)*
        RacingLineSamplesPerSegment+bucket;
}

inline LineProfile AnalyzeRacingLine(const Timeline& timeline,int slot,
    TimeRange selection={},bool useSelection=false,
    double minimumConfidence=0.82) noexcept {
    LineProfile out;
    if(!ValidSlot(slot)||timeline.Size()<2||
       (useSelection&&!selection.Valid())||!Finite(minimumConfidence)||
       minimumConfidence<0.80||minimumConfidence>1.0)return out;
    out.slot=slot;
    out.attempt=timeline.First()->attempt;
    out.revision=timeline.First()->revision;
    out.actor=timeline.First()->cars[static_cast<std::size_t>(slot)].actor;
    for(std::size_t i=0;i<timeline.Size();++i) {
        const Frame* frame=timeline.At(i);
        if(!frame||ValidateFrame(*frame)!=Reject::None)return {};
        if(useSelection&&!selection.Contains(frame->activeSeconds))continue;
        const auto& car=frame->cars[static_cast<std::size_t>(slot)];
        if(car.actor!=out.actor||frame->attempt!=out.attempt||
           frame->revision!=out.revision)return {};
        const auto projection=ProjectReferenceCourse(car.position);
        if(!projection.valid)return {};
        ++out.sourceSamples;
        if(!projection.onReferenceRoad||car.roadConfidence<minimumConfidence) {
            ++out.outsideReferenceRoad;
            continue;
        }
        const auto index=RacingLineIndex(projection);
        if(index>=RacingLineCells)return {};
        auto& cell=out.cells[index];
        if(cell.observations==0)cell.firstSeconds=frame->activeSeconds;
        if(!cell.lateralCm.Push(projection.crossTrackCm)||
           !cell.speedKmh.Push(SpeedKmh(Length(car.velocity)))||
           !cell.brake.Push(car.brake)||
           !cell.steering.Push(car.steering))return {};
        cell.lastSeconds=frame->activeSeconds;
        cell.minimumRoadConfidence=std::min(cell.minimumRoadConfidence,
            car.roadConfidence);
        ++cell.observations;
        ++out.onReferenceRoad;
    }
    for(auto& cell:out.cells) {
        if(cell.observations>0)++out.populatedCells;
        if(cell.observations>=4){
            cell.enoughForVariance=true;
            ++out.supportedCells;
        }
    }
    out.valid=out.sourceSamples>=2&&out.onReferenceRoad>=2;
    return out;
}

inline LineOverlayPoint BuildRacingLineOverlay(const LineProfile& profile,
    std::size_t index,std::size_t minimumSamples=4) noexcept {
    LineOverlayPoint out;
    if(!profile.valid||index>=RacingLineCells||minimumSamples<2||
       minimumSamples>128)return out;
    const auto& cell=profile.cells[index];
    if(cell.observations<minimumSamples)return out;
    const std::size_t section=index/RacingLineSamplesPerSegment;
    const std::size_t bin=index%RacingLineSamplesPerSegment;
    const Point start=ReferenceCircuitCorners[section];
    const Point end=ReferenceCircuitCorners[(section+1)%4];
    const Point direction=end-start;
    const double len=Length(direction);
    if(len<=0.0||!Finite(len))return out;
    const double fraction=(static_cast<double>(bin)+0.5)/
        RacingLineSamplesPerSegment;
    const Point center=start+direction*fraction;
    const Point normal{-direction.y/len,direction.x/len,0.0};
    const Point approximate=center+normal*cell.lateralCm.mean;
    if(!Bounded(approximate,MaximumPositionCm))return out;
    out.valid=true;
    out.samples=cell.observations;
    out.segment=static_cast<int>(section);
    out.segmentFraction=fraction;
    out.meanPosition=approximate;
    out.meanSpeedKmh=cell.speedKmh.mean;
    out.lateralSpreadCm=cell.lateralCm.StdDev();
    out.averageBrake=cell.brake.mean;
    return out;
}

struct LineDifferenceCell final {
    bool valid=false;
    std::size_t index=0;
    std::uint64_t baselineSamples=0;
    std::uint64_t candidateSamples=0;
    double lateralMeanDeltaCm=0.0;
    double lateralDispersionDeltaCm=0.0;
    double speedDeltaKmh=0.0;
    double brakingInputDelta=0.0;
    bool officialPerformanceDelta=false;
};

struct LineComparison final {
    bool valid=false;
    std::size_t comparableCells=0;
    std::size_t unsupportedCells=0;
    double meanAbsoluteLateralDifferenceCm=0.0;
    double maximumAbsoluteLateralDifferenceCm=0.0;
    double meanSpeedDeltaKmh=0.0;
    double meanBrakingDelta=0.0;
    std::array<LineDifferenceCell,RacingLineCells> cells{};
};

inline LineComparison CompareRacingLines(const LineProfile& base,
    const LineProfile& candidate,std::size_t minimumSamples=4) noexcept {
    LineComparison out;
    if(!base.valid||!candidate.valid||minimumSamples<2||minimumSamples>128)return out;
    double totalSeparation=0.0;
    double speed=0.0;
    double brake=0.0;
    for(std::size_t i=0;i<RacingLineCells;++i) {
        const auto& x=base.cells[i];
        const auto& y=candidate.cells[i];
        if(x.observations<minimumSamples||y.observations<minimumSamples) {
            if(x.observations||y.observations)++out.unsupportedCells;
            continue;
        }
        LineDifferenceCell row;
        row.valid=true;
        row.index=i;
        row.baselineSamples=x.observations;
        row.candidateSamples=y.observations;
        row.lateralMeanDeltaCm=y.lateralCm.mean-x.lateralCm.mean;
        row.lateralDispersionDeltaCm=y.lateralCm.StdDev()-x.lateralCm.StdDev();
        row.speedDeltaKmh=y.speedKmh.mean-x.speedKmh.mean;
        row.brakingInputDelta=y.brake.mean-x.brake.mean;
        if(!Finite(row.lateralMeanDeltaCm)||
           !Finite(row.lateralDispersionDeltaCm)||!Finite(row.speedDeltaKmh)||
           !Finite(row.brakingInputDelta))return {};
        out.cells[i]=row;
        ++out.comparableCells;
        const double separation=std::abs(row.lateralMeanDeltaCm);
        totalSeparation+=separation;
        out.maximumAbsoluteLateralDifferenceCm=std::max(
            out.maximumAbsoluteLateralDifferenceCm,separation);
        speed+=row.speedDeltaKmh;
        brake+=row.brakingInputDelta;
    }
    if(out.comparableCells==0)return out;
    const double denominator=static_cast<double>(out.comparableCells);
    out.meanAbsoluteLateralDifferenceCm=totalSeparation/denominator;
    out.meanSpeedDeltaKmh=speed/denominator;
    out.meanBrakingDelta=brake/denominator;
    out.valid=Finite(out.meanAbsoluteLateralDifferenceCm)&&
        Finite(out.meanSpeedDeltaKmh)&&Finite(out.meanBrakingDelta);
    return out;
}

} // namespace latebrake::studio
