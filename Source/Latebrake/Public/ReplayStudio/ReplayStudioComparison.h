#pragma once
#include "ReplayStudio/ReplayStudioSession.h"
#include "ReplayStudio/ReplayStudioCourse.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::studio {

struct SampledCarComparison final {
    bool valid=false;
    int slot=-1;
    std::uint64_t observationsFirst=0;
    std::uint64_t observationsSecond=0;
    double meanSpeedDeltaKmh=0.0;
    double sampledDistanceDeltaMeters=0.0;
    double sampledBrakingDeltaSeconds=0.0;
    double sampledSteeringDelta=0.0;
    double proximityDeltaSeconds=0.0;
    double meanConfidenceDelta=0.0;
    double referenceRoadOffsetDeltaCm=0.0;
    double sampleCoverageRatio=0.0;
    bool officialCarClassificationKnown=false;
};

struct SessionComparison final {
    bool valid=false;
    bool sameAttempt=false;
    bool sameRoster=false;
    std::uint64_t attemptFirst=0;
    std::uint64_t attemptSecond=0;
    std::uint64_t sourceFramesFirst=0;
    std::uint64_t sourceFramesSecond=0;
    double sampledDurationDeltaSeconds=0.0;
    double coverageDelta=0.0;
    std::array<SampledCarComparison,CarCount> cars{};
    bool officialRaceRankingKnown=false;
    bool changesSavedProgress=false;
};

inline SessionComparison CompareSessions(const Session& first,
    const Session& second) noexcept {
    SessionComparison out;
    if(!first.Sealed()||!second.Sealed()||
       !first.Readout().valid||!second.Readout().valid||
       !first.Quality().valid||!second.Quality().valid)return out;
    out.attemptFirst=first.Readout().attempt;
    out.attemptSecond=second.Readout().attempt;
    out.sameAttempt=out.attemptFirst==out.attemptSecond;
    out.sameRoster=true;
    for(std::size_t i=0;i<CarCount;++i)
        if(first.Frames().First()->cars[i].actor!=
           second.Frames().First()->cars[i].actor)
            out.sameRoster=false;
    out.sourceFramesFirst=first.Readout().acceptedFrames;
    out.sourceFramesSecond=second.Readout().acceptedFrames;
    out.sampledDurationDeltaSeconds=second.Statistics().sampledSeconds-
        first.Statistics().sampledSeconds;
    out.coverageDelta=second.Quality().coverage-first.Quality().coverage;
    if(!Finite(out.sampledDurationDeltaSeconds)||!Finite(out.coverageDelta))return {};
    for(std::size_t i=0;i<CarCount;++i) {
        const auto& a=first.Statistics().cars[i];
        const auto& b=second.Statistics().cars[i];
        const auto moments=CompareCars(a,b);
        const auto courseA=AnalyzeCourse(first.Frames(),static_cast<int>(i));
        const auto courseB=AnalyzeCourse(second.Frames(),static_cast<int>(i));
        const auto trafficA=FocusTraffic(first.Traffic(),static_cast<int>(i));
        const auto trafficB=FocusTraffic(second.Traffic(),static_cast<int>(i));
        if(!moments.valid||!courseA.valid||!courseB.valid||
           !trafficA.valid||!trafficB.valid)return {};
        auto& row=out.cars[i];
        row.slot=static_cast<int>(i);
        row.observationsFirst=a.acceptedFrames;
        row.observationsSecond=b.acceptedFrames;
        row.meanSpeedDeltaKmh=b.speedKmh.mean-a.speedKmh.mean;
        row.sampledDistanceDeltaMeters=b.distanceMeters-a.distanceMeters;
        row.sampledBrakingDeltaSeconds=b.brakingSeconds-a.brakingSeconds;
        row.sampledSteeringDelta=b.steeringMagnitude.mean-a.steeringMagnitude.mean;
        row.proximityDeltaSeconds=trafficB.totalProximitySeconds-
            trafficA.totalProximitySeconds;
        row.meanConfidenceDelta=second.Quality().cars[i].meanContactConfidence-
            first.Quality().cars[i].meanContactConfidence;
        double offsetA=0.0,offsetB=0.0;
        for(std::size_t j=0;j<4;++j) {
            offsetA=std::max(offsetA,courseA.segments[j].largestOffsetCm);
            offsetB=std::max(offsetB,courseB.segments[j].largestOffsetCm);
        }
        row.referenceRoadOffsetDeltaCm=offsetB-offsetA;
        const double minCount=static_cast<double>(std::min(a.acceptedFrames,b.acceptedFrames));
        const double maxCount=static_cast<double>(std::max(a.acceptedFrames,b.acceptedFrames));
        row.sampleCoverageRatio=maxCount>0.0?minCount/maxCount:0.0;
        row.valid=Finite(row.meanSpeedDeltaKmh)&&
            Finite(row.sampledDistanceDeltaMeters)&&
            Finite(row.sampledBrakingDeltaSeconds)&&
            Finite(row.sampledSteeringDelta)&&
            Finite(row.proximityDeltaSeconds)&&
            Finite(row.meanConfidenceDelta)&&
            Finite(row.referenceRoadOffsetDeltaCm)&&
            Finite(row.sampleCoverageRatio)&&row.sampleCoverageRatio>0.0;
        if(!row.valid)return {};
    }
    out.valid=true;
    return out;
}

struct HistoricalSeries final {
    bool valid=false;
    std::size_t count=0;
    std::array<SessionReadout,12> runs{};
    std::uint64_t totalAcceptedFrames=0;
    double meanSampledDurationSeconds=0.0;
    double maximumSampledDurationSeconds=0.0;
    double shortestSampledDurationSeconds=0.0;
    bool officialLeaderboard=false;
};

inline HistoricalSeries SummarizeSessions(std::span<const SessionReadout> readouts) noexcept {
    HistoricalSeries summary;
    if(readouts.empty()||readouts.size()>summary.runs.size())return summary;
    summary.shortestSampledDurationSeconds=std::numeric_limits<double>::infinity();
    for(std::size_t i=0;i<readouts.size();++i) {
        const auto& run=readouts[i];
        if(!run.valid||run.attempt==0||run.acceptedFrames<2||
           !Finite(run.firstSeconds)||!Finite(run.lastSeconds)||
           run.lastSeconds<=run.firstSeconds)return {};
        for(std::size_t j=0;j<i;++j)
            if(readouts[j].attempt==run.attempt&&
               readouts[j].revision==run.revision)
                return {};
        const double duration=run.lastSeconds-run.firstSeconds;
        summary.runs[summary.count++]=run;
        summary.totalAcceptedFrames+=run.acceptedFrames;
        summary.meanSampledDurationSeconds+=duration;
        summary.maximumSampledDurationSeconds=
            std::max(summary.maximumSampledDurationSeconds,duration);
        summary.shortestSampledDurationSeconds=
            std::min(summary.shortestSampledDurationSeconds,duration);
    }
    summary.meanSampledDurationSeconds/=static_cast<double>(summary.count);
    summary.valid=true;
    return summary;
}

} // namespace latebrake::studio
