#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioFrameRate.h"
#include <cassert>
#include <cmath>
#include <limits>
using namespace latebrake::studio;
static Timeline MakeCadence(bool skip=false,bool jitter=false) {
    Timeline timeline;
    double seconds=0;
    for(unsigned i=1;i<=100;++i) {
        double dt=jitter && (i%5==0)?0.08:0.05;
        seconds+=dt;
        auto frame=fixture::MakeFrame(skip?i+i/20:i,seconds);
        frame.deltaSeconds=dt;
        assert(timeline.Record(frame).accepted);
    }
    return timeline;
}
int main() {
    const auto smooth=MakeCadence();
    auto report=AnalyzeFrameCadence(smooth);
    assert(report.valid);
    assert(FrameCadenceConsistent(report));
    assert(report.frames==100);
    assert(report.transitions==99);
    assert(report.sourceFramesSkipped==0);
    assert(report.nonAdjacentIntervals==0);
    assert(report.retainedRuns==1);
    assert(report.At(0)->frames==100);
    assert(report.At(0)->sourceSequenceContinuous);
    assert(!report.At(0)->officialRaceContinuity);
    assert(!report.At(1));
    assert(std::abs(report.samplingFrequencyHz-20.0)<1e-6);
    assert(std::abs(report.deltaMinimum-0.05)<1e-6);
    assert(std::abs(report.deltaMaximum-0.05)<1e-6);
    assert(report.meanAbsoluteJitter<1e-6);
    assert(report.deltaStdDev<1e-6);
    assert(!report.provesConstantFrameRate);
    assert(!report.validatesUnrealFramePacing);
    auto interrupted=AnalyzeFrameCadence(MakeCadence(true));
    assert(interrupted.valid);
    assert(interrupted.sourceFramesSkipped==5);
    assert(interrupted.nonAdjacentIntervals==5);
    assert(interrupted.retainedRuns>=4);
    assert(FrameCadenceConsistent(interrupted));
    auto varied=AnalyzeFrameCadence(MakeCadence(false,true));
    assert(varied.valid);
    assert(varied.deltaStdDev>0);
    assert(varied.jitteredIntervals>0);
    assert(varied.longIntervals>0);
    assert(varied.samplingFrequencyHz<report.samplingFrequencyHz);
    assert(FrameCadenceConsistent(varied));
    const auto diff=CompareFrameCadence(report,varied);
    assert(diff.valid);
    assert(diff.effectiveFrequencyDifferenceHz<0);
    assert(diff.meanDeltaDifferenceSeconds>0);
    assert(diff.meanJitterDifferenceSeconds>0);
    assert(!diff.officialTimeElapsedDifference);
    assert(!CompareFrameCadence({},varied).valid);
    assert(!AnalyzeFrameCadence(Timeline{}).valid);
    FrameCadencePolicy bad{};
    bad.preferredDeltaSeconds=std::numeric_limits<double>::quiet_NaN();
    assert(!AnalyzeFrameCadence(smooth,bad).valid);
    bad={};bad.minimumRunFrames=1;
    assert(!bad.Valid());
    assert(!AnalyzeFrameCadence(smooth,{},TimeRange{2,1},true).valid);
    auto scoped=AnalyzeFrameCadence(smooth,{},TimeRange{1.0,3.0},true);
    assert(scoped.valid);
    assert(scoped.frames==41);
    assert(scoped.observedSeconds<report.observedSeconds);
    assert(FrameCadenceConsistent(scoped));
    auto onlyEnd=AnalyzeFrameCadence(smooth,{},TimeRange{4.0,5.0},true);
    assert(onlyEnd.valid);
    assert(onlyEnd.frames<=21);
    auto corrupted=report;
    corrupted.deltaHistogram[0]+=1;
    assert(!FrameCadenceConsistent(corrupted));
    corrupted=report;
    corrupted.runs[0].officialRaceContinuity=true;
    assert(!FrameCadenceConsistent(corrupted));
}
