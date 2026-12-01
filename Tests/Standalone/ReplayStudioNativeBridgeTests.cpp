#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioNativeBridge.h"
#include <cassert>
#include <memory>
using namespace latebrake::studio;
int main() {
    latebrake::FleetReplayCapture mock;
    for(unsigned i=1;i<=100;++i) {
        const auto sample=fixture::MakeFrame(i,i*0.05);
        latebrake::PhysicalReplayFrame native;
        native.Session=sample.attempt;
        native.SessionRevision=sample.revision;
        native.SourceFrame=sample.sourceFrame;
        native.ActiveClockSeconds=sample.activeSeconds;
        native.SourceDeltaSeconds=sample.deltaSeconds;
        native.AllSixEngineActorsObserved=sample.allSixActorsObserved;
        for(std::size_t j=0;j<CarCount;++j) {
            const auto& a=sample.cars[j];
            auto& b=native.Cars[j];
            b.Actor=a.actor;
            b.WorldXcm=a.position.x;
            b.WorldYcm=a.position.y;
            b.WorldZcm=a.position.z;
            b.VelocityXcmps=a.velocity.x;
            b.VelocityYcmps=a.velocity.y;
            b.VelocityZcmps=a.velocity.z;
            b.HeadingRadians=a.headingRadians;
            b.ThrottleNormalized=a.throttle;
            b.BrakeNormalized=a.brake;
            b.SteeringNormalized=a.steering;
            b.RoadContactConfidence=a.roadConfidence;
            b.ActualChaosBodyObserved=a.physicalBodyObserved;
            b.OriginalRoadPhysicalContact=a.roadContactObserved;
            b.EngineClockRunning=a.engineClockRunning;
        }
        mock.testFrames.push_back(native);
    }
    assert(!BuildFromFrozenCapture(mock));
    mock.testFrozen=true;
    auto session=BuildFromFrozenCapture(mock);
    assert(session&&session->Sealed());
    assert(session->Frames().Size()==100);
    assert(session->Readout().acceptedFrames==100);
    assert(session->Readout().attempt==17);
    assert(!session->Imported());
    assert(session->Quality().valid);
    assert(!session->Readout().grantsRecord);
    mock.testFrames[35].Cars[2].OriginalRoadPhysicalContact=false;
    assert(!BuildFromFrozenCapture(mock));
    mock.testFrames[35].Cars[2].OriginalRoadPhysicalContact=true;
    assert(BuildFromFrozenCapture(mock));
    const auto restored=mock.testFrames;
    const auto expectReject=[&](std::size_t index,
        const auto& mutator) {
        mock.testFrames=restored;
        mutator(mock.testFrames[index]);
        assert(!BuildFromFrozenCapture(mock));
    };
    expectReject(12,[](auto& frame){frame.Cars[0].Actor=0;});
    expectReject(12,[](auto& frame){frame.Cars[0].Actor=frame.Cars[1].Actor;});
    expectReject(12,[](auto& frame){frame.Cars[0].RoadContactConfidence=0.1;});
    expectReject(12,[](auto& frame){frame.Cars[0].ActualChaosBodyObserved=false;});
    expectReject(12,[](auto& frame){frame.Cars[0].EngineClockRunning=false;});
    expectReject(12,[](auto& frame){frame.Cars[0].OriginalRoadPhysicalContact=false;});
    expectReject(12,[](auto& frame){frame.Cars[0].ThrottleNormalized=2.0;});
    expectReject(12,[](auto& frame){frame.Cars[0].BrakeNormalized=-0.1;});
    expectReject(12,[](auto& frame){frame.Cars[0].SteeringNormalized=4.0;});
    expectReject(12,[](auto& frame){frame.Cars[0].VelocityXcmps=99999999.0;});
    expectReject(12,[](auto& frame){frame.Cars[0].WorldXcm=999999999.0;});
    expectReject(12,[](auto& frame){frame.SourceOnly=false;});
    expectReject(12,[](auto& frame){frame.AllSixEngineActorsObserved=false;});
    expectReject(12,[](auto& frame){frame.Session=0;});
    expectReject(12,[](auto& frame){frame.SessionRevision=4;});
    expectReject(12,[](auto& frame){frame.SourceFrame=1;});
    expectReject(12,[](auto& frame){frame.ActiveClockSeconds=0.0;});
    expectReject(12,[](auto& frame){frame.ActiveClockSeconds=999999.0;});
    expectReject(12,[](auto& frame){frame.SourceDeltaSeconds=0.0;});
    expectReject(12,[](auto& frame){frame.SourceDeltaSeconds=0.5;});
    expectReject(12,[](auto& frame){frame.Cars[0].HeadingRadians=99999.0;});
    mock.testFrames=restored;
    // A successfully rebuilt snapshot is independent of later changes to the
    // mutable capture. The exact original six-car source is copied once.
    auto independent=BuildFromFrozenCapture(mock);
    assert(independent&&independent->Sealed());
    const auto originalFrame=independent->Frames().At(12)->cars[0].position;
    mock.testFrames[12].Cars[0].WorldXcm+=1000.0;
    assert(independent->Frames().At(12)->cars[0].position.x==originalFrame.x);
    mock.testFrames=restored;
    // Capacity and minimum-source gates apply before any gameplay-facing
    // review can be produced. No imported archive path is involved.
    mock.testFrames.resize(1);
    assert(!BuildFromFrozenCapture(mock));
    mock.testFrames=restored;
    mock.testFrames.insert(mock.testFrames.end(),restored.begin(),restored.end());
    assert(!BuildFromFrozenCapture(mock));
    mock.testFrames=restored;
    mock.testFrozen=false;
    assert(!BuildFromFrozenCapture(mock));
    mock.testFrozen=true;
    assert(BuildFromFrozenCapture(mock));
}
