#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioTrails.h"
#include <cassert>
using namespace latebrake::studio;
int main() {
    const auto timeline=fixture::MakeTimeline(200);
    const Rect map{10,10,640,360};
    auto trail=BuildReplayTrail(timeline,0,map);
    assert(trail.valid);
    assert(trail.segmentCount>0);
    assert(trail.segmentCount<=MaximumTrailSegments);
    assert(trail.actor==100);
    assert(!trail.drawingChangesGame);
    for(std::size_t i=0;i<trail.segmentCount;++i) {
        const auto& segment=trail.segments[i];
        assert(segment.valid);
        assert(segment.lastFrame>segment.firstFrame);
        assert(segment.begin.valid&&segment.end.valid);
        assert(!segment.provesPhysicalContact);
    }
    assert(!BuildReplayTrail(timeline,-1,map).valid);
    assert(!BuildReplayTrail(timeline,2,{}).valid);
    assert(!BuildReplayTrail(timeline,2,map,{},false,0).valid);
    assert(!BuildReplayTrail(timeline,2,map,{},false,257).valid);
    const auto limited=BuildReplayTrail(timeline,2,map,{},false,16);
    assert(limited.valid);
    assert(limited.segmentCount<=16);
    auto view=timeline.Evaluate(2.0);
    auto markers=BuildReplayMapMarkers(view,map,0);
    assert(markers.valid);
    assert(markers.visible==6);
    assert(markers.cars[0].actor==100);
    assert(!markers.authoritativePosition);
    assert(HitReplayMarker(markers,markers.cars[0].center.x,
                           markers.cars[0].center.y)==0);
    assert(HitReplayMarker(markers,-300,-300)==-1);
    assert(!BuildReplayMapMarkers(view,map,-1).valid);
}
