#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioCourse.h"
#include <cassert>
#include <limits>
using namespace latebrake::studio;
int main() {
    assert(ReferenceCircuitLengthMeters()>100.0);
    auto p=ProjectReferenceCourse({2800,-1800,0});
    assert(p.valid);
    assert(p.distanceToCenterlineCm<0.01);
    assert(p.onReferenceRoad);
    assert(!p.checkpointPassed);
    assert(!p.authoritativeRoadContact);
    p=ProjectReferenceCourse({0,0,0});
    assert(p.valid);
    assert(!p.onReferenceRoad);
    assert(!ProjectReferenceCourse({std::numeric_limits<double>::infinity(),0,0}).valid);
    auto sample=fixture::MakeFrame(1,0.05);
    const auto corner=ObserveReferenceCorner(sample,0);
    assert(!corner.valid);
    sample.cars[0].position={2800,-1800,0};
    const auto corner2=ObserveReferenceCorner(sample,0);
    assert(corner2.valid);
    assert(!corner2.officialGateCrossing);
    auto timeline=fixture::MakeTimeline(60);
    auto analysis=AnalyzeCourse(timeline,0);
    assert(analysis.valid);
    assert(analysis.observedSamples==60);
    assert(analysis.referenceCircuitLengthMeters>0.0);
    assert(!analysis.canEvaluateOfficialLaps);
    assert(!AnalyzeCourse(timeline,-1).valid);
    assert(!AnalyzeCourse(timeline,6).valid);
    assert(AnalyzeCourse(timeline,1,{0.1,1.5},true).valid);
    assert(!AnalyzeCourse(timeline,1,{1.5,0.1},true).valid);
}
