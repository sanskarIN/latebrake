#pragma once
#include "ReplayStudio/ReplayStudioTimeline.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

namespace latebrake::studio {

inline constexpr std::size_t HeatmapWidth = 32;
inline constexpr std::size_t HeatmapHeight = 24;
inline constexpr std::size_t HeatmapCells = HeatmapWidth*HeatmapHeight;
inline constexpr double HeatmapMinXcm=-4200.0;
inline constexpr double HeatmapMaxXcm=4200.0;
inline constexpr double HeatmapMinYcm=-3000.0;
inline constexpr double HeatmapMaxYcm=3000.0;

struct HeatCell final {
    std::uint64_t samples=0;
    double observedSeconds=0.0;
    double summedSpeedKmh=0.0;
    double maximumSpeedKmh=0.0;
    double summedBraking=0.0;
    double summedSteering=0.0;
    std::uint64_t lowConfidenceSamples=0;
    double AverageSpeedKmh() const noexcept {
        return samples? summedSpeedKmh/static_cast<double>(samples):0.0;
    }
    double AverageBrake() const noexcept {
        return samples? summedBraking/static_cast<double>(samples):0.0;
    }
};

struct HeatmapProjection final {
    bool valid=false;
    std::size_t x=0;
    std::size_t y=0;
    double u=0.0;
    double v=0.0;
};

inline HeatmapProjection ProjectHeatmap(Point p) noexcept {
    if(!Finite(p)||p.x<HeatmapMinXcm||p.x>HeatmapMaxXcm||
       p.y<HeatmapMinYcm||p.y>HeatmapMaxYcm) return {};
    const double u=(p.x-HeatmapMinXcm)/(HeatmapMaxXcm-HeatmapMinXcm);
    const double v=(p.y-HeatmapMinYcm)/(HeatmapMaxYcm-HeatmapMinYcm);
    return {true,std::min(HeatmapWidth-1,static_cast<std::size_t>(u*HeatmapWidth)),
        std::min(HeatmapHeight-1,static_cast<std::size_t>(v*HeatmapHeight)),u,v};
}

struct CarHeatmap final {
    bool valid=false;
    int slot=-1;
    std::uint64_t actor=0;
    std::uint64_t observations=0;
    std::uint64_t outOfBoundsSamples=0;
    double observedSeconds=0.0;
    std::array<HeatCell,HeatmapCells> cells{};
    const HeatCell* Cell(std::size_t x,std::size_t y) const noexcept {
        if(x>=HeatmapWidth||y>=HeatmapHeight)return nullptr;
        return &cells[y*HeatmapWidth+x];
    }
    std::uint64_t OccupiedCells() const noexcept {
        std::uint64_t count=0;
        for(const auto& cell:cells)if(cell.samples)++count;
        return count;
    }
    const HeatCell* MostObservedCell() const noexcept {
        const HeatCell* result=nullptr;
        for(const auto& cell:cells)
            if(cell.samples && (!result||cell.samples>result->samples))result=&cell;
        return result;
    }
};

inline CarHeatmap BuildCarHeatmap(const Timeline& timeline,int slot,
    TimeRange range={},bool filterRange=false) noexcept {
    CarHeatmap out;
    if(!ValidSlot(slot)||timeline.Size()<2||
       (filterRange&&!range.Valid())) return out;
    out.slot=slot;
    const Frame* previous=nullptr;
    for(std::size_t i=0;i<timeline.Size();++i) {
        const Frame* frame=timeline.At(i);
        if(filterRange&&!range.Contains(frame->activeSeconds)) {
            previous=nullptr;
            continue;
        }
        const auto& car=frame->cars[static_cast<std::size_t>(slot)];
        if(!ValidCar(car)) return {};
        if(!out.actor)out.actor=car.actor;
        if(out.actor!=car.actor) return {};
        const auto projected=ProjectHeatmap(car.position);
        if(!projected.valid) {
            ++out.outOfBoundsSamples;
            previous=frame;
            continue;
        }
        auto& cell=out.cells[projected.y*HeatmapWidth+projected.x];
        ++cell.samples;
        ++out.observations;
        const double speed=SpeedKmh(Length(car.velocity));
        cell.summedSpeedKmh+=speed;
        cell.maximumSpeedKmh=std::max(cell.maximumSpeedKmh,speed);
        cell.summedBraking+=car.brake;
        cell.summedSteering+=std::abs(car.steering);
        if(car.roadConfidence<0.9)++cell.lowConfidenceSamples;
        if(previous) {
            if(ValidateTransition(*previous,*frame)!=Reject::None)return {};
            const double dt=frame->activeSeconds-previous->activeSeconds;
            cell.observedSeconds+=dt;
            out.observedSeconds+=dt;
        }
        previous=frame;
    }
    out.valid=out.observations>=2&&out.observedSeconds>0.0&&
        Finite(out.observedSeconds);
    return out;
}

struct HeatmapComparison final {
    bool valid=false;
    std::uint64_t sharedCells=0;
    std::uint64_t onlyFirstCells=0;
    std::uint64_t onlySecondCells=0;
    double overlapRatio=0.0;
    double speedDeltaKmh=0.0;
    double brakeDelta=0.0;
};

inline HeatmapComparison CompareHeatmaps(const CarHeatmap& a,
    const CarHeatmap& b) noexcept {
    HeatmapComparison out;
    if(!a.valid||!b.valid)return out;
    double weightedSpeedA=0.0,weightedSpeedB=0.0;
    double weightedBrakeA=0.0,weightedBrakeB=0.0;
    std::uint64_t countA=0,countB=0;
    for(std::size_t i=0;i<HeatmapCells;++i) {
        const auto& left=a.cells[i];
        const auto& right=b.cells[i];
        if(left.samples&&right.samples)++out.sharedCells;
        else if(left.samples)++out.onlyFirstCells;
        else if(right.samples)++out.onlySecondCells;
        weightedSpeedA+=left.summedSpeedKmh;
        weightedSpeedB+=right.summedSpeedKmh;
        weightedBrakeA+=left.summedBraking;
        weightedBrakeB+=right.summedBraking;
        countA+=left.samples;
        countB+=right.samples;
    }
    const auto unionCells=out.sharedCells+out.onlyFirstCells+out.onlySecondCells;
    if(unionCells==0||countA==0||countB==0)return out;
    out.overlapRatio=static_cast<double>(out.sharedCells)/unionCells;
    out.speedDeltaKmh=weightedSpeedB/countB-weightedSpeedA/countA;
    out.brakeDelta=weightedBrakeB/countB-weightedBrakeA/countA;
    out.valid=Finite(out.overlapRatio)&&Finite(out.speedDeltaKmh)&&
        Finite(out.brakeDelta);
    return out;
}

} // namespace latebrake::studio
