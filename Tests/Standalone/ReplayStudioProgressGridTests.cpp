#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioProgressGrid.h"
#include <cassert>
#include <cmath>
#include <limits>
using namespace latebrake::studio;
static Timeline CourseDrive(double speed=400.0,double brake=0.0) {
    Timeline result;
    for(unsigned i=1;i<=120;++i) {
        auto frame=fixture::MakeFrame(i,i*0.05);
        for(auto& car:frame.cars) {
            car.position={2800.0,-1800.0+10.0*i,0.0};
            car.velocity={0.0,speed,0.0};
            car.brake=brake;
        }
        assert(result.Record(frame).accepted);
    }
    return result;
}
int main() {
    const auto a=CourseDrive();
    const auto b=CourseDrive(250.0,0.5);
    auto grid=AnalyzeProgressGrid(a,0);
    assert(grid.valid);
    assert(grid.attempt==17);
    assert(grid.observedFrames==120);
    assert(grid.coveredCells>=4);
    assert(grid.qualifiedCells>0);
    assert(grid.observedIntervals>100);
    assert(grid.omittedBoundaryIntervals>0);
    assert(grid.offReferenceSamples==0);
    assert(grid.retainedSeconds>5.0);
    assert(grid.retainedDistanceMeters>0);
    assert(!grid.grantsGateCredit);
    assert(!grid.officialLapTimeKnown);
    assert(ProgressGridSelfConsistent(grid));
    auto other=AnalyzeProgressGrid(b,0);
    assert(other.valid);
    assert(ProgressGridSelfConsistent(other));
    const auto comparison=CompareProgressGrids(grid,other);
    assert(comparison.valid);
    assert(comparison.comparableCells>0);
    assert(comparison.averageSpeedDeltaKmh<0);
    assert(comparison.meanBrakingShareDelta>0);
    assert(comparison.greatestObservedSlowdownCell>=0);
    assert(!comparison.establishesLapPerformance);
    const auto same=CompareProgressGrids(grid,grid);
    assert(same.valid);
    assert(std::abs(same.averageSpeedDeltaKmh)<1e-8);
    assert(std::abs(same.meanBrakingShareDelta)<1e-8);
    assert(!CompareProgressGrids({},other).valid);
    auto corrupted=grid;
    corrupted.retainedSeconds+=4.0;
    assert(!ProgressGridSelfConsistent(corrupted));
    corrupted=grid;
    corrupted.cells[0].brakingSeconds+=20;
    assert(!ProgressGridSelfConsistent(corrupted));
    assert(!AnalyzeProgressGrid(a,-1).valid);
    assert(!AnalyzeProgressGrid(a,6).valid);
    assert(!AnalyzeProgressGrid(Timeline{},0).valid);
    assert(!AnalyzeProgressGrid(a,0,{},false,0.5).valid);
    assert(!AnalyzeProgressGrid(a,0,TimeRange{4,3},true).valid);
    const auto selection=AnalyzeProgressGrid(a,0,TimeRange{2,4},true);
    assert(selection.valid);
    assert(selection.observedFrames<grid.observedFrames);
    assert(selection.retainedSeconds<grid.retainedSeconds);
    assert(ProgressGridSelfConsistent(selection));
    Timeline offRoad;
    for(unsigned i=1;i<=50;++i) {
        auto frame=fixture::MakeFrame(i,i*0.05);
        for(auto& car:frame.cars)car.position={10.0*i,8000.0,0.0};
        assert(offRoad.Record(frame).accepted);
    }
    auto out=AnalyzeProgressGrid(offRoad,0);
    assert(!out.valid);
    assert(out.offReferenceSamples==50);
    assert(out.coveredCells==0);
    assert(!ProgressGridSelfConsistent(out));
    auto bad=a;
    // The timeline accepts a fixed immutable sequence, so repeated reads
    // must produce the same deterministic bin and interval accounting.
    assert(AnalyzeProgressGrid(bad,0).observedIntervals==grid.observedIntervals);
    assert(ProgressCellIndex(ProjectReferenceCourse({2800,-1800,0}))<ProgressBins);
    assert(ProgressCellIndex(CourseProjection{})==ProgressBins);
}
