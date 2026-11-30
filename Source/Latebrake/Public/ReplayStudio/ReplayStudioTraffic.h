#pragma once
#include "ReplayStudio/ReplayStudioStatistics.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

inline constexpr std::size_t PairCount=(CarCount*(CarCount-1))/2;
inline constexpr double CloseTrafficDistanceCm=1200.0;
inline constexpr double SideBySideDistanceCm=750.0;
inline constexpr double TrafficMinimumRelativeSpeedCmps=70.0;

inline constexpr std::size_t PairIndex(std::size_t first, std::size_t second) noexcept {
    if(first>=CarCount||second>=CarCount||first>=second) return PairCount;
    return first*(2*CarCount-first-1)/2+(second-first-1);
}

struct PairObservation final {
    bool valid=false;
    int first=-1;
    int second=-1;
    std::uint64_t actorFirst=0;
    std::uint64_t actorSecond=0;
    double seconds=0.0;
    double gapCm=0.0;
    double lateralGapCm=0.0;
    double longitudinalGapCm=0.0;
    double closingCmps=0.0;
    double speedDifferenceCmps=0.0;
    double headingDifferenceRadians=0.0;
    bool close=false;
    bool sideBySide=false;
    bool separating=false;
    bool officialPass=false;
    bool collisionConfirmed=false;
};

inline PairObservation ObservePair(const Observation& observation,
    int first,int second) noexcept {
    PairObservation out;
    if(!ValidObservation(observation)||!ValidSlot(first)||!ValidSlot(second)||
       first>=second) return out;
    const CarSample& a=observation.cars[static_cast<std::size_t>(first)];
    const CarSample& b=observation.cars[static_cast<std::size_t>(second)];
    const Point relative=b.position-a.position;
    const double cosA=std::cos(a.headingRadians);
    const double sinA=std::sin(a.headingRadians);
    const Point forward{cosA,sinA,0.0};
    const Point sideways{-sinA,cosA,0.0};
    const double gap=Length(relative);
    const double along=Dot(relative,forward);
    const double lateral=Dot(relative,sideways);
    const double closing=gap>1e-6 ? -Dot(relative,b.velocity-a.velocity)/gap:0.0;
    const double speedDifference=Length(b.velocity)-Length(a.velocity);
    if(!Finite(gap)||!Finite(along)||!Finite(lateral)||
       !Finite(closing)||!Finite(speedDifference)) return out;
    out.valid=true;
    out.first=first;
    out.second=second;
    out.actorFirst=a.actor;
    out.actorSecond=b.actor;
    out.seconds=observation.seconds;
    out.gapCm=gap;
    out.longitudinalGapCm=along;
    out.lateralGapCm=lateral;
    out.closingCmps=closing;
    out.speedDifferenceCmps=speedDifference;
    out.headingDifferenceRadians=WrapAngle(b.headingRadians-a.headingRadians);
    out.close=gap<=CloseTrafficDistanceCm;
    out.sideBySide=gap<=SideBySideDistanceCm && std::abs(along)<500.0 &&
        std::abs(lateral)<=SideBySideDistanceCm;
    out.separating=closing<-TrafficMinimumRelativeSpeedCmps;
    return out;
}

struct PairStatistics final {
    bool valid=false;
    int first=-1;
    int second=-1;
    std::uint64_t observations=0;
    std::uint64_t closeSamples=0;
    std::uint64_t sideBySideSamples=0;
    std::uint64_t approachingSamples=0;
    std::uint64_t recedingSamples=0;
    double closestCm=std::numeric_limits<double>::infinity();
    double closestSeconds=0.0;
    double sampledCloseSeconds=0.0;
    double sampledSideBySideSeconds=0.0;
    double strongestClosingCmps=0.0;
    double largestSeparationCmps=0.0;
    StreamingMoments gapsCm{};
    StreamingMoments closingCmps{};
    bool hasOfficialPassVerdict=false;
};

struct TrafficStatistics final {
    bool valid=false;
    std::uint64_t attempt=0;
    double firstSeconds=0.0;
    double lastSeconds=0.0;
    std::array<PairStatistics,PairCount> pairs{};
    std::uint64_t rejectedSamples=0;
    bool inferredCollision=false;
};

inline TrafficStatistics AnalyzeTraffic(const Timeline& timeline,
    TimeRange range={}, bool filterRange=false) noexcept {
    TrafficStatistics out;
    if(timeline.Size()<2 || (filterRange&&!range.Valid())) return out;
    out.attempt=timeline.First()->attempt;
    std::size_t pair=0;
    for(int i=0;i<static_cast<int>(CarCount);++i)
        for(int j=i+1;j<static_cast<int>(CarCount);++j) {
            out.pairs[pair].first=i;
            out.pairs[pair].second=j;
            ++pair;
        }
    const Frame* previous=nullptr;
    std::uint64_t accepted=0;
    for(std::size_t n=0;n<timeline.Size();++n) {
        const Frame* current=timeline.At(n);
        if(!current) return {};
        if(filterRange && !range.Contains(current->activeSeconds)) {
            previous=nullptr;
            continue;
        }
        if(accepted==0) out.firstSeconds=current->activeSeconds;
        out.lastSeconds=current->activeSeconds;
        ++accepted;
        Observation view;
        view.valid=true;
        view.attempt=current->attempt;
        view.revision=current->revision;
        view.seconds=current->activeSeconds;
        view.lowerFrame=current->sourceFrame;
        view.upperFrame=current->sourceFrame;
        view.cars=current->cars;
        if(!ValidObservation(view)) return {};
        pair=0;
        for(int i=0;i<static_cast<int>(CarCount);++i) {
            for(int j=i+1;j<static_cast<int>(CarCount);++j) {
                auto observed=ObservePair(view,i,j);
                if(!observed.valid) return {};
                auto& stats=out.pairs[pair++];
                ++stats.observations;
                if(observed.close) ++stats.closeSamples;
                if(observed.sideBySide) ++stats.sideBySideSamples;
                if(observed.closingCmps>TrafficMinimumRelativeSpeedCmps)
                    ++stats.approachingSamples;
                if(observed.separating) ++stats.recedingSamples;
                if(observed.gapCm<stats.closestCm) {
                    stats.closestCm=observed.gapCm;
                    stats.closestSeconds=current->activeSeconds;
                }
                stats.strongestClosingCmps=std::max(stats.strongestClosingCmps,
                    observed.closingCmps);
                stats.largestSeparationCmps=std::max(stats.largestSeparationCmps,
                    -observed.closingCmps);
                if(!stats.gapsCm.Push(observed.gapCm) ||
                   !stats.closingCmps.Push(observed.closingCmps)) return {};
                if(previous) {
                    if(ValidateTransition(*previous,*current)!=Reject::None)
                        return {};
                    const double dt=current->activeSeconds-previous->activeSeconds;
                    if(observed.close) stats.sampledCloseSeconds+=dt;
                    if(observed.sideBySide) stats.sampledSideBySideSeconds+=dt;
                }
            }
        }
        previous=current;
    }
    out.valid=accepted>=2 && out.lastSeconds>out.firstSeconds;
    for(auto& stats:out.pairs) {
        stats.valid=out.valid && stats.observations==accepted &&
            stats.gapsCm.count==accepted &&
            Finite(stats.closestCm) && Finite(stats.sampledCloseSeconds) &&
            Finite(stats.sampledSideBySideSeconds);
        if(!stats.valid) out.valid=false;
    }
    return out;
}

struct TrafficFocus final {
    bool valid=false;
    int slot=-1;
    int nearestOpponent=-1;
    double nearestGapCm=0.0;
    double closestObservedSeconds=0.0;
    double totalProximitySeconds=0.0;
    double strongestClosingCmps=0.0;
    std::size_t comparedOpponents=0;
    bool officialRankingKnown=false;
};

inline TrafficFocus FocusTraffic(const TrafficStatistics& statistics,
    int slot) noexcept {
    TrafficFocus out;
    if(!statistics.valid||!ValidSlot(slot))return out;
    out.slot=slot;
    out.nearestGapCm=std::numeric_limits<double>::infinity();
    for(const auto& pair:statistics.pairs) {
        if(!pair.valid || (pair.first!=slot&&pair.second!=slot)) continue;
        ++out.comparedOpponents;
        out.totalProximitySeconds+=pair.sampledCloseSeconds;
        out.strongestClosingCmps=std::max(out.strongestClosingCmps,
            pair.strongestClosingCmps);
        if(pair.closestCm<out.nearestGapCm) {
            out.nearestGapCm=pair.closestCm;
            out.nearestOpponent=pair.first==slot?pair.second:pair.first;
            out.closestObservedSeconds=pair.closestSeconds;
        }
    }
    out.valid=out.comparedOpponents==CarCount-1 &&
        Finite(out.nearestGapCm) && out.nearestOpponent>=0;
    return out;
}

} // namespace latebrake::studio
