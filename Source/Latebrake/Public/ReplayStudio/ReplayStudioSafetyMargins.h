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

inline constexpr std::size_t SafetyPairCount=CarCount*(CarCount-1)/2;

struct MarginSettings final {
    double nearDistanceCm=1200.0;
    double veryNearDistanceCm=550.0;
    double minimumClosingSpeedCmps=75.0;
    double maximumLookaheadSeconds=3.0;
    double minimumConfidence=0.80;
    bool Valid() const noexcept {
        return Finite(nearDistanceCm)&&nearDistanceCm>=250.0&&
            nearDistanceCm<=3000.0&&Finite(veryNearDistanceCm)&&
            veryNearDistanceCm>=100.0&&veryNearDistanceCm<nearDistanceCm&&
            Finite(minimumClosingSpeedCmps)&&minimumClosingSpeedCmps>=10.0&&
            minimumClosingSpeedCmps<=2000.0&&
            Finite(maximumLookaheadSeconds)&&maximumLookaheadSeconds>=0.2&&
            maximumLookaheadSeconds<=8.0&&Finite(minimumConfidence)&&
            minimumConfidence>=0.8&&minimumConfidence<=1.0;
    }
};

struct RelativeProjection final {
    bool valid=false;
    int firstSlot=-1;
    int secondSlot=-1;
    double observedSeparationCm=0.0;
    double closingSpeedCmps=0.0;
    double timeToNearestSeconds=0.0;
    double projectedNearestSeparationCm=0.0;
    double projectionHorizonSeconds=0.0;
    double observedRoadConfidence=0.0;
    bool withinLookahead=false;
    bool couldEstablishCollision=false;
    bool authoritativeCarOrder=false;
};

inline RelativeProjection ProjectPairMargin(const Frame& frame,int first,
    int second,MarginSettings settings={}) noexcept {
    RelativeProjection out;
    if(!settings.Valid()||ValidateFrame(frame)!=Reject::None||
       !ValidSlot(first)||!ValidSlot(second)||first==second)return out;
    const auto& a=frame.cars[static_cast<std::size_t>(first)];
    const auto& b=frame.cars[static_cast<std::size_t>(second)];
    const Point separation=b.position-a.position;
    const Point relativeSpeed=b.velocity-a.velocity;
    const double gap=Length(separation);
    const double relativeSquare=SquaredDistance(relativeSpeed,{});
    if(!Finite(gap)||!Finite(relativeSquare))return out;
    double nearest=0.0;
    double projected=gap;
    if(relativeSquare>1.0e-12) {
        nearest=std::clamp(-Dot(separation,relativeSpeed)/relativeSquare,
            0.0,settings.maximumLookaheadSeconds);
        projected=Length(separation+relativeSpeed*nearest);
    }
    if(!Finite(nearest)||!Finite(projected))return out;
    const double closing=gap>TimeEpsilon?
        std::max(0.0,-Dot(separation,relativeSpeed)/gap):0.0;
    out.valid=true;
    out.firstSlot=first;
    out.secondSlot=second;
    out.observedSeparationCm=gap;
    out.closingSpeedCmps=closing;
    out.timeToNearestSeconds=nearest;
    out.projectedNearestSeparationCm=projected;
    out.projectionHorizonSeconds=settings.maximumLookaheadSeconds;
    out.observedRoadConfidence=std::min(a.roadConfidence,b.roadConfidence);
    out.withinLookahead=nearest>0.0&&
        nearest<settings.maximumLookaheadSeconds&&
        closing>=settings.minimumClosingSpeedCmps;
    return out;
}

struct MarginPairSummary final {
    bool valid=false;
    int firstSlot=-1;
    int secondSlot=-1;
    std::uint64_t observations=0;
    double minimumObservedCm=std::numeric_limits<double>::infinity();
    double minimumProjectedCm=std::numeric_limits<double>::infinity();
    double maximumMeasuredClosingCmps=0.0;
    double nearSeconds=0.0;
    double veryNearSeconds=0.0;
    double potentialApproachSeconds=0.0;
    double closestObservedClock=0.0;
    double closestProjectedClock=0.0;
    std::uint64_t lowConfidenceSamples=0;
    bool collisionDetermined=false;
};

struct MarginReview final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::uint64_t frames=0;
    double observedSeconds=0.0;
    std::array<MarginPairSummary,SafetyPairCount> pairs{};
    bool officialIncidentDecision=false;
    const MarginPairSummary* Pair(int first,int second) const noexcept {
        if(!ValidSlot(first)||!ValidSlot(second)||first==second)return nullptr;
        if(first>second)std::swap(first,second);
        std::size_t index=0;
        for(int a=0;a<static_cast<int>(CarCount);++a)
            for(int b=a+1;b<static_cast<int>(CarCount);++b,++index)
                if(a==first&&b==second)return &pairs[index];
        return nullptr;
    }
};

inline MarginReview ReviewSafetyMargins(const Timeline& timeline,
    MarginSettings settings={},TimeRange range={},bool useRange=false) noexcept {
    MarginReview out;
    if(!settings.Valid()||timeline.Size()<2||
       (useRange&&!range.Valid()))return out;
    const Frame* first=timeline.First();
    if(!first)return out;
    out.attempt=first->attempt;
    out.revision=first->revision;
    std::size_t index=0;
    for(int a=0;a<static_cast<int>(CarCount);++a)
        for(int b=a+1;b<static_cast<int>(CarCount);++b) {
            auto& pair=out.pairs[index++];
            pair.firstSlot=a;
            pair.secondSlot=b;
        }
    const Frame* previous=nullptr;
    for(std::size_t i=0;i<timeline.Size();++i) {
        const auto* frame=timeline.At(i);
        if(!frame||ValidateFrame(*frame)!=Reject::None||
           frame->attempt!=out.attempt||frame->revision!=out.revision)return {};
        if(useRange&&!range.Contains(frame->activeSeconds)) {
            previous=nullptr;continue;
        }
        if(previous&&ValidateTransition(*previous,*frame)!=Reject::None)return {};
        const double dt=previous?frame->activeSeconds-previous->activeSeconds:0.0;
        out.observedSeconds+=dt;
        ++out.frames;
        std::size_t pairIndex=0;
        for(int a=0;a<static_cast<int>(CarCount);++a) {
            for(int b=a+1;b<static_cast<int>(CarCount);++b) {
                auto projection=ProjectPairMargin(*frame,a,b,settings);
                if(!projection.valid)return {};
                auto& summary=out.pairs[pairIndex++];
                if(projection.observedRoadConfidence<settings.minimumConfidence) {
                    ++summary.lowConfidenceSamples;
                    continue;
                }
                ++summary.observations;
                const double gap=projection.observedSeparationCm;
                if(gap<summary.minimumObservedCm) {
                    summary.minimumObservedCm=gap;
                    summary.closestObservedClock=frame->activeSeconds;
                }
                if(projection.projectedNearestSeparationCm<summary.minimumProjectedCm) {
                    summary.minimumProjectedCm=projection.projectedNearestSeparationCm;
                    summary.closestProjectedClock=frame->activeSeconds;
                }
                summary.maximumMeasuredClosingCmps=std::max(
                    summary.maximumMeasuredClosingCmps,projection.closingSpeedCmps);
                if(gap<settings.nearDistanceCm)summary.nearSeconds+=dt;
                if(gap<settings.veryNearDistanceCm)summary.veryNearSeconds+=dt;
                if(projection.withinLookahead&&
                   projection.projectedNearestSeparationCm<settings.nearDistanceCm)
                    summary.potentialApproachSeconds+=dt;
            }
        }
        previous=frame;
    }
    if(out.frames<2||!Finite(out.observedSeconds)||out.observedSeconds<=0.0)
        return {};
    for(auto& summary:out.pairs) {
        summary.valid=summary.observations>0;
        if(!summary.valid){
            summary.minimumObservedCm=0.0;
            summary.minimumProjectedCm=0.0;
        }
    }
    out.valid=true;
    return out;
}

struct MarginComparison final {
    bool valid=false;
    std::size_t comparablePairs=0;
    double totalNearSecondsDelta=0.0;
    double meanClosestObservedDeltaCm=0.0;
    double minimumGapDeltaCm=0.0;
    double largestClosingSpeedDeltaCmps=0.0;
    bool officialSafetyRating=false;
};

inline MarginComparison CompareSafetyMargins(const MarginReview& baseline,
    const MarginReview& other) noexcept {
    MarginComparison out;
    if(!baseline.valid||!other.valid)return out;
    double gapTotal=0.0;
    for(std::size_t i=0;i<SafetyPairCount;++i) {
        const auto& a=baseline.pairs[i];
        const auto& b=other.pairs[i];
        if(!a.valid||!b.valid||a.firstSlot!=b.firstSlot||
           a.secondSlot!=b.secondSlot)continue;
        if(!out.comparablePairs)
            out.minimumGapDeltaCm=b.minimumObservedCm-a.minimumObservedCm;
        else
            out.minimumGapDeltaCm=std::min(out.minimumGapDeltaCm,
                b.minimumObservedCm-a.minimumObservedCm);
        ++out.comparablePairs;
        gapTotal+=b.minimumObservedCm-a.minimumObservedCm;
        out.totalNearSecondsDelta+=b.nearSeconds-a.nearSeconds;
        out.largestClosingSpeedDeltaCmps=std::max(
            out.largestClosingSpeedDeltaCmps,
            std::abs(b.maximumMeasuredClosingCmps-a.maximumMeasuredClosingCmps));
    }
    if(!out.comparablePairs)return out;
    out.meanClosestObservedDeltaCm=gapTotal/static_cast<double>(out.comparablePairs);
    out.valid=Finite(out.meanClosestObservedDeltaCm)&&
        Finite(out.totalNearSecondsDelta)&&Finite(out.minimumGapDeltaCm)&&
        Finite(out.largestClosingSpeedDeltaCmps);
    return out;
}

} // namespace latebrake::studio
