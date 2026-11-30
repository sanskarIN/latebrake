#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioNativeBridge.h"
#include "ReplayStudio/ReplayStudioReviewSnapshot.h"
#include "ReplayStudio/ReplayStudioEvidenceChecklist.h"
#include "ReplayStudio/ReplayStudioPracticePlan.h"
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory>

using namespace latebrake::studio;
static latebrake::PhysicalReplayFrame ConvertFixture(const Frame& frame) {
    latebrake::PhysicalReplayFrame result;
    result.Session=frame.attempt;
    result.SessionRevision=frame.revision;
    result.SourceFrame=frame.sourceFrame;
    result.ActiveClockSeconds=frame.activeSeconds;
    result.SourceDeltaSeconds=frame.deltaSeconds;
    result.AllSixEngineActorsObserved=frame.allSixActorsObserved;
    result.SourceOnly=frame.sourceOnly;
    for(std::size_t i=0;i<CarCount;++i) {
        const auto& a=frame.cars[i];
        auto& b=result.Cars[i];
        b.Actor=a.actor;
        b.WorldXcm=a.position.x;
        b.WorldYcm=a.position.y;
        b.WorldZcm=a.position.z;
        b.VelocityXcmps=a.velocity.x;
        b.VelocityYcmps=a.velocity.y;
        b.VelocityZcmps=a.velocity.z;
        b.HeadingRadians=a.headingRadians;
        b.SteeringNormalized=a.steering;
        b.ThrottleNormalized=a.throttle;
        b.BrakeNormalized=a.brake;
        b.RoadContactConfidence=a.roadConfidence;
        b.ActualChaosBodyObserved=a.physicalBodyObserved;
        b.OriginalRoadPhysicalContact=a.roadContactObserved;
        b.EngineClockRunning=a.engineClockRunning;
    }
    return result;
}
int main() {
    latebrake::FleetReplayCapture mock;
    for(int i=1;i<=130;++i)
        mock.testFrames.push_back(ConvertFixture(fixture::MakeFrame(i,i*0.05)));
    assert(!BuildFromFrozenCapture(mock));
    mock.testFrozen=true;
    auto session=BuildFromFrozenCapture(mock);
    assert(session&&session->Sealed());
    assert(!session->Imported());
    assert(session->Readout().acceptedFrames==130);
    for(int slot=0;slot<6;++slot) {
        auto snapshot=BuildReviewSnapshot(*session,slot);
        assert(ValidateReviewSnapshot(snapshot));
        assert(snapshot.observedFrames==130);
        assert(snapshot.provenanceAudited);
        assert(snapshot.sourceContentFingerprinted);
        assert(snapshot.confidence==ReviewConfidence::SourceConsistent);
        assert(!snapshot.nativeEngineOriginProven);
        assert(!snapshot.qualifiesOfficialRaceResult);
        const auto plan=BuildPracticePlan(*session,slot);
        assert(ValidatePracticePlan(plan));
        assert(plan.qualifiedEvidence);
        assert(plan.focusSlot==slot);
        assert(plan.count>0);
        auto evidence=BuildEvidenceChecklist(*session);
        assert(ValidateEvidenceChecklist(evidence));
        assert(evidence.canShowReadOnlySummary);
        assert(evidence.notEvaluated==2);
        assert(!evidence.authorizesOfficialResults);
    }
    // After a native freeze the local replay continues to have its own
    // immutable frame copy even if the legacy capture is reset/destroyed.
    mock.testFrames.clear();
    mock.testFrozen=false;
    assert(session->Sealed());
    assert(session->Frames().Size()==130);
    assert(ValidateReviewSnapshot(BuildReviewSnapshot(*session)));
    assert(ValidateEvidenceChecklist(BuildEvidenceChecklist(*session)));
    ArchivePolicy consent;
    consent.userConfirmedLocalArchive=true;
    consent.includeRawActorIdentifiers=true;
    auto exported=session->SaveLocalArchive(consent);
    assert(exported.receipt.valid);
    auto imported=std::make_unique<Session>();
    assert(imported->LoadArchive(exported.bytes));
    assert(imported->Imported());
    auto importedSnapshot=BuildReviewSnapshot(*imported);
    assert(ValidateReviewSnapshot(importedSnapshot));
    assert(importedSnapshot.samplesImported);
    assert(importedSnapshot.confidence==ReviewConfidence::ImportedUntrusted);
    assert(!importedSnapshot.cars[0].adequateForInterpretation);
    auto externalPlan=BuildPracticePlan(*imported,0);
    assert(ValidatePracticePlan(externalPlan));
    assert(!externalPlan.qualifiedEvidence);
    auto externalEvidence=BuildEvidenceChecklist(*imported);
    assert(ValidateEvidenceChecklist(externalEvidence));
    assert(externalEvidence.notEvaluated==2);
}
