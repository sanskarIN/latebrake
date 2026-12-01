#pragma once
#include "ReplayStudio/ReplayStudioTimeline.h"
#include "ReplayStudio/ReplayStudioStatistics.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

inline constexpr std::size_t CadenceBuckets=10;
inline constexpr std::size_t CadenceRunsCapacity=96;

struct FrameCadencePolicy final {
    double preferredDeltaSeconds=0.05;
    double jitterToleranceSeconds=0.015;
    double longIntervalSeconds=0.08;
    std::size_t minimumRunFrames=3;
    bool Valid() const noexcept {
        return Finite(preferredDeltaSeconds)&&preferredDeltaSeconds>=0.005&&
            preferredDeltaSeconds<=MaximumDeltaSeconds&&
            Finite(jitterToleranceSeconds)&&jitterToleranceSeconds>=0.001&&
            jitterToleranceSeconds<=0.05&&
            Finite(longIntervalSeconds)&&longIntervalSeconds>=preferredDeltaSeconds&&
            longIntervalSeconds<=MaximumDeltaSeconds&&
            minimumRunFrames>=2&&minimumRunFrames<=60;
    }
};

struct CadenceRun final {
    bool valid=false;
    std::uint64_t firstFrame=0;
    std::uint64_t lastFrame=0;
    std::size_t frames=0;
    double firstSeconds=0.0;
    double lastSeconds=0.0;
    double observedSeconds=0.0;
    double averageSampleIntervalSeconds=0.0;
    bool sourceSequenceContinuous=false;
    bool officialRaceContinuity=false;
};

struct FrameCadenceReport final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::size_t frames=0;
    std::size_t transitions=0;
    std::uint64_t sourceFramesSkipped=0;
    std::size_t nonAdjacentIntervals=0;
    std::size_t jitteredIntervals=0;
    std::size_t longIntervals=0;
    double firstSeconds=0.0;
    double lastSeconds=0.0;
    double observedSeconds=0.0;
    double samplingFrequencyHz=0.0;
    double deltaMinimum=0.0;
    double deltaMaximum=0.0;
    double deltaMean=0.0;
    double deltaStdDev=0.0;
    double meanAbsoluteJitter=0.0;
    double reportedDeltaDisagreementSeconds=0.0;
    std::array<std::uint64_t,CadenceBuckets> deltaHistogram{};
    std::array<CadenceRun,CadenceRunsCapacity> runs{};
    std::size_t retainedRuns=0;
    std::size_t droppedRuns=0;
    bool provesConstantFrameRate=false;
    bool validatesUnrealFramePacing=false;
    const CadenceRun* At(std::size_t index) const noexcept {
        return index<retainedRuns?&runs[index]:nullptr;
    }
};

inline FrameCadenceReport AnalyzeFrameCadence(const Timeline& timeline,
    FrameCadencePolicy policy={},TimeRange selection={},
    bool filter=false) noexcept {
    FrameCadenceReport out;
    if(!policy.Valid()||timeline.Size()<2||(filter&&!selection.Valid()))
        return out;
    out.attempt=timeline.First()->attempt;
    out.revision=timeline.First()->revision;
    StreamingMoments moments;
    double absoluteJitter=0.0;
    CadenceRun active{};
    const auto flush=[&]() noexcept {
        if(active.frames>=policy.minimumRunFrames&&
           active.lastSeconds>active.firstSeconds) {
            active.valid=true;
            active.observedSeconds=active.lastSeconds-active.firstSeconds;
            active.averageSampleIntervalSeconds=active.observedSeconds/
                static_cast<double>(active.frames-1);
            active.sourceSequenceContinuous=true;
            if(out.retainedRuns<CadenceRunsCapacity)
                out.runs[out.retainedRuns++]=active;
            else {
                std::move(out.runs.begin()+1,out.runs.end(),out.runs.begin());
                out.runs.back()=active;
                ++out.droppedRuns;
            }
        }
        active={};
    };
    const Frame* previous=nullptr;
    for(std::size_t i=0;i<timeline.Size();++i) {
        const Frame* frame=timeline.At(i);
        if(!frame||ValidateFrame(*frame)!=Reject::None||
           frame->attempt!=out.attempt||frame->revision!=out.revision)
            return {};
        if(filter&&!selection.Contains(frame->activeSeconds)){
            flush();previous=nullptr;continue;
        }
        if(out.frames==0)out.firstSeconds=frame->activeSeconds;
        out.lastSeconds=frame->activeSeconds;
        ++out.frames;
        if(!previous){
            active.firstFrame=frame->sourceFrame;
            active.lastFrame=frame->sourceFrame;
            active.firstSeconds=frame->activeSeconds;
            active.lastSeconds=frame->activeSeconds;
            active.frames=1;
            previous=frame;
            continue;
        }
        if(ValidateTransition(*previous,*frame)!=Reject::None)return {};
        const double dt=frame->activeSeconds-previous->activeSeconds;
        ++out.transitions;
        out.observedSeconds+=dt;
        if(!moments.Push(dt))return {};
        const double jitter=std::abs(dt-policy.preferredDeltaSeconds);
        absoluteJitter+=jitter;
        if(jitter>policy.jitterToleranceSeconds)++out.jitteredIntervals;
        if(dt>=policy.longIntervalSeconds)++out.longIntervals;
        const auto bucket=std::min(CadenceBuckets-1,
            static_cast<std::size_t>(dt/MaximumDeltaSeconds*CadenceBuckets));
        ++out.deltaHistogram[bucket];
        const auto difference=frame->sourceFrame-previous->sourceFrame;
        if(difference>1u) {
            out.sourceFramesSkipped+=difference-1u;
            ++out.nonAdjacentIntervals;
            flush();
            active.firstFrame=frame->sourceFrame;
            active.lastFrame=frame->sourceFrame;
            active.firstSeconds=frame->activeSeconds;
            active.lastSeconds=frame->activeSeconds;
            active.frames=1;
        }else {
            active.lastFrame=frame->sourceFrame;
            active.lastSeconds=frame->activeSeconds;
            ++active.frames;
        }
        out.reportedDeltaDisagreementSeconds+=std::abs(dt-frame->deltaSeconds);
        previous=frame;
    }
    flush();
    if(out.frames<2||out.transitions==0||!Finite(out.observedSeconds)||
       out.observedSeconds<=0.0)return {};
    out.samplingFrequencyHz=static_cast<double>(out.transitions)/out.observedSeconds;
    out.deltaMinimum=moments.minimum;
    out.deltaMaximum=moments.maximum;
    out.deltaMean=moments.mean;
    out.deltaStdDev=moments.StdDev();
    out.meanAbsoluteJitter=absoluteJitter/static_cast<double>(out.transitions);
    out.valid=Finite(out.samplingFrequencyHz)&&Finite(out.deltaStdDev)&&
        Finite(out.meanAbsoluteJitter)&&
        Finite(out.reportedDeltaDisagreementSeconds);
    return out;
}

struct CadenceDifference final {
    bool valid=false;
    double effectiveFrequencyDifferenceHz=0.0;
    double meanDeltaDifferenceSeconds=0.0;
    double meanJitterDifferenceSeconds=0.0;
    double varianceDifferenceSeconds=0.0;
    std::int64_t sourceSkipDifference=0;
    std::int64_t longIntervalDifference=0;
    bool officialTimeElapsedDifference=false;
};

inline CadenceDifference CompareFrameCadence(const FrameCadenceReport& a,
    const FrameCadenceReport& b) noexcept {
    CadenceDifference out;
    if(!a.valid||!b.valid||a.sourceFramesSkipped>INT64_MAX||
       b.sourceFramesSkipped>INT64_MAX||
       a.longIntervals>INT64_MAX||b.longIntervals>INT64_MAX)return out;
    out.effectiveFrequencyDifferenceHz=b.samplingFrequencyHz-a.samplingFrequencyHz;
    out.meanDeltaDifferenceSeconds=b.deltaMean-a.deltaMean;
    out.meanJitterDifferenceSeconds=b.meanAbsoluteJitter-a.meanAbsoluteJitter;
    out.varianceDifferenceSeconds=b.deltaStdDev-a.deltaStdDev;
    out.sourceSkipDifference=static_cast<std::int64_t>(b.sourceFramesSkipped)-
        static_cast<std::int64_t>(a.sourceFramesSkipped);
    out.longIntervalDifference=static_cast<std::int64_t>(b.longIntervals)-
        static_cast<std::int64_t>(a.longIntervals);
    out.valid=Finite(out.effectiveFrequencyDifferenceHz)&&
        Finite(out.meanDeltaDifferenceSeconds)&&
        Finite(out.meanJitterDifferenceSeconds)&&
        Finite(out.varianceDifferenceSeconds);
    return out;
}

inline bool FrameCadenceConsistent(const FrameCadenceReport& view) noexcept {
    if(!view.valid||view.frames<2||view.transitions+1!=view.frames)return false;
    std::uint64_t histogramCount=0;
    for(auto n:view.deltaHistogram)histogramCount+=n;
    std::size_t retained=0;
    for(std::size_t i=0;i<view.retainedRuns;++i) {
        const auto& run=view.runs[i];
        if(!run.valid||run.frames<2||run.lastFrame<run.firstFrame||
           run.lastSeconds<=run.firstSeconds||
           run.officialRaceContinuity)return false;
        ++retained;
    }
    return histogramCount==view.transitions&&retained==view.retainedRuns&&
        view.deltaMinimum<=view.deltaMean&&view.deltaMean<=view.deltaMaximum&&
        !view.provesConstantFrameRate&&!view.validatesUnrealFramePacing;
}

} // namespace latebrake::studio
