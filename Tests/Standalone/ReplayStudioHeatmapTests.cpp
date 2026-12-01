#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioHeatmap.h"
#include <cassert>
using namespace latebrake::studio;
int main() {
    assert(ProjectHeatmap({0,0,0}).valid);
    assert(!ProjectHeatmap({9000,0,0}).valid);
    const auto corner=ProjectHeatmap({4200,3000,0});
    assert(corner.valid&&corner.x==31&&corner.y==23);
    const auto timeline=fixture::MakeTimeline(100);
    const auto heat=BuildCarHeatmap(timeline,0);
    assert(heat.valid);
    assert(heat.observations==100);
    assert(heat.outOfBoundsSamples==0);
    assert(heat.OccupiedCells()>0);
    assert(heat.MostObservedCell());
    const auto cell=heat.Cell(ProjectHeatmap({5,0,0}).x,ProjectHeatmap({5,0,0}).y);
    assert(cell&&cell->samples>0);
    assert(!heat.Cell(HeatmapWidth,0));
    assert(!heat.Cell(0,HeatmapHeight));
    const auto second=BuildCarHeatmap(timeline,1);
    assert(second.valid);
    const auto comparison=CompareHeatmaps(heat,second);
    assert(comparison.valid);
    assert(comparison.overlapRatio>=0.0&&comparison.overlapRatio<=1.0);
    assert(!BuildCarHeatmap(timeline,-1).valid);
    assert(!BuildCarHeatmap(timeline,6).valid);
    assert(!BuildCarHeatmap(timeline,2,{0.0,0.0},true).valid);
    assert(BuildCarHeatmap(timeline,2,{1.0,2.0},true).valid);
}
