#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioRacingLine.h"
#include <cassert>
#include <cmath>
#include <limits>
using namespace latebrake::studio;

static Timeline DrivingLine(double lateral=0.0,int n=300) {
    Timeline timeline;
    for(int i=0;i<n;++i) {
        auto frame=fixture::MakeFrame(static_cast<unsigned>(i+1),(i+1)*0.05);
        const double fraction=static_cast<double>(i%60)/60.0;
        const double x=2800.0;
        const double y=-1800.0+1000.0*fraction;
        for(auto& car:frame.cars) {
            car.position={x-lateral,y,0};
            car.velocity={0,200,0};
        }
        // The fixture only represents a discontinuity-free trajectory when
        // y wraps: reset a new test per straight progression, not per lap.
        if(i>=60)break;
        assert(timeline.Record(frame).accepted);
    }
    return timeline;
}
int main() {
    const auto a=DrivingLine();
    const auto b=DrivingLine(90.0);
    const auto pa=AnalyzeRacingLine(a,0);
    const auto pb=AnalyzeRacingLine(b,0);
    assert(pa.valid&&pb.valid);
    assert(pa.sourceSamples==60);
    assert(pa.onReferenceRoad==60);
    assert(pa.outsideReferenceRoad==0);
    assert(pa.populatedCells>0);
    assert(pa.supportedCells>0);
    assert(!pa.changesOfficialLine);
    assert(!AnalyzeRacingLine(a,-1).valid);
    assert(!AnalyzeRacingLine(a,6).valid);
    assert(!AnalyzeRacingLine(Timeline{},0).valid);
    assert(!AnalyzeRacingLine(a,0,TimeRange{3,2},true).valid);
    assert(!AnalyzeRacingLine(a,0,{},false,1.1).valid);
    const auto identical=CompareRacingLines(pa,pa);
    assert(identical.valid);
    assert(identical.comparableCells>0);
    assert(identical.meanAbsoluteLateralDifferenceCm<1e-8);
    const auto different=CompareRacingLines(pa,pb);
    assert(different.valid);
    assert(different.meanAbsoluteLateralDifferenceCm>80.0);
    assert(different.meanAbsoluteLateralDifferenceCm<100.0);
    assert(different.maximumAbsoluteLateralDifferenceCm>=
        different.meanAbsoluteLateralDifferenceCm);
    assert(!CompareRacingLines({},pa).valid);
    assert(!CompareRacingLines(pa,pb,129).valid);
    bool found=false;
    for(std::size_t i=0;i<RacingLineCells;++i) {
        if(pa.cells[i].observations>=4) {
            const auto overlay=BuildRacingLineOverlay(pa,i);
            assert(overlay.valid);
            assert(overlay.samples>=4);
            assert(overlay.meanSpeedKmh>0);
            assert(Bounded(overlay.meanPosition,MaximumPositionCm));
            assert(!overlay.checkedCameraOcclusion);
            found=true;
        }
    }
    assert(found);
    assert(!BuildRacingLineOverlay(pa,RacingLineCells).valid);
    assert(!BuildRacingLineOverlay(pa,0,129).valid);
    assert(!BuildRacingLineOverlay(LineProfile{},0).valid);
    auto only=AnalyzeRacingLine(a,0,TimeRange{1.0,1.6},true);
    assert(only.valid);
    assert(only.sourceSamples<pa.sourceSamples);
    Timeline far;
    for(int i=1;i<=30;++i) {
        auto frame=fixture::MakeFrame(i,i*0.05);
        for(auto& c:frame.cars){c.position={i*5.0,9000.0,0};}
        assert(far.Record(frame).accepted);
    }
    auto outside=AnalyzeRacingLine(far,0);
    assert(!outside.valid);
    assert(outside.sourceSamples==30);
    assert(outside.outsideReferenceRoad==30);
}
