#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioFrameAudit.h"
#include <cassert>
#include <cmath>
#include <limits>
using namespace latebrake::studio;
int main() {
    const auto timeline=fixture::MakeTimeline(80);
    const auto report=AuditTimeline(timeline);
    assert(report.valid&&report.readOnly&&!report.hasGameplayAuthority);
    assert(report.checked==80&&report.transitions==79);
    assert(report.directSuccessors==79&&report.skippedSourceFrames==0);
    assert(report.evidenceWasComplete&&report.incidentCount==0);
    assert(report.peakResidualCm<1e-8);
    const Frame a=fixture::MakeFrame(1,0.05);
    Frame b=fixture::MakeFrame(2,0.10);
    auto observation=AuditFrameTransition(a,b);
    assert(observation.valid && observation.directSuccessor);
    assert(std::abs(observation.wallDelta-0.05)<1e-9);
    assert(std::abs(observation.speedKmh[0]-3.6)<1e-8);
    b.revision+=1;
    observation=AuditFrameTransition(a,b);
    assert(!observation.valid&&observation.concern==AuditConcern::ContextMismatch);
    b.revision=a.revision;
    b.cars[1].actor=b.cars[0].actor;
    observation=AuditFrameTransition(a,b);
    assert(!observation.valid&&observation.concern==AuditConcern::ActorCollision);
    b=fixture::MakeFrame(2,0.10);
    b.cars[0].position.x=50000;
    observation=AuditFrameTransition(a,b);
    assert(!observation.valid && observation.concern==AuditConcern::ExcessiveMotion);
    b=fixture::MakeFrame(2,0.10);
    b.cars[3].roadConfidence=0.0;
    assert(AuditFrameTransition(a,b).concern==AuditConcern::MissingChassis);
    b=fixture::MakeFrame(10,0.10);
    assert(AuditFrameTransition(a,b).concern==AuditConcern::SourceGap);
    b=fixture::MakeFrame(2,0.06);
    assert(AuditFrameTransition(a,b).concern==AuditConcern::ClockFault);
    b=fixture::MakeFrame(2,0.10);
    b.cars[0].headingRadians=0.35;
    observation=AuditFrameTransition(a,b);
    assert(observation.valid&&observation.maximumHeadingRateRadPerSecond>6.9);
    const auto empty=AuditTimeline({});
    assert(!empty.valid&&!empty.evidenceWasComplete);
    return 0;
}
