#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioReviewSnapshot.h"
#include <cassert>
#include <memory>

using namespace latebrake::studio;
static std::unique_ptr<Session> Build(int count,bool imported=false,double extra=0.0) {
    auto s=std::make_unique<Session>();
    for(int i=1;i<=count;++i) {
        auto frame=fixture::MakeFrame(i,i*0.05);
        frame.cars[0].throttle=extra;
        assert(s->Record(frame));
    }
    assert(s->Seal(imported));
    return s;
}
int main() {
    auto empty=std::make_unique<Session>();
    assert(!BuildReviewSnapshot(*empty).valid);
    auto standard=Build(120);
    auto view=BuildReviewSnapshot(*standard);
    assert(view.valid);
    assert(ValidateReviewSnapshot(view));
    assert(view.attempt==17&&view.revision==3);
    assert(view.observedFrames==120);
    assert(view.insightCount>0);
    assert(view.practiceGoalCount>0);
    assert(view.provenanceAudited&&view.sourceContentFingerprinted);
    assert(!view.qualifiesOfficialRaceResult);
    assert(!view.controlsLiveRace);
    assert(!view.nativeEngineOriginProven);
    assert(view.confidence==ReviewConfidence::SourceConsistent);
    for(int slot=0;slot<6;++slot) {
        const auto* row=view.At(slot);
        assert(row&&ValidReviewCarRow(*row));
        assert(row->slot==slot);
        assert(row->observedFrames==120);
        assert(row->trajectoryMeanResidualCm<1.0e-8);
        assert(!row->officialResultPositionKnown);
        assert(!row->gameplayActorModified);
        assert(row->adequateForInterpretation);
    }
    assert(!view.At(-1));
    assert(!view.At(6));
    auto shortRun=Build(8);
    auto shortReview=BuildReviewSnapshot(*shortRun);
    assert(ValidateReviewSnapshot(shortReview));
    assert(shortReview.confidence==ReviewConfidence::ShortSource);
    assert(!shortReview.cars[0].adequateForInterpretation);
    auto import=Build(120,true);
    auto importedReview=BuildReviewSnapshot(*import);
    assert(ValidateReviewSnapshot(importedReview));
    assert(importedReview.confidence==ReviewConfidence::ImportedUntrusted);
    assert(importedReview.samplesImported);
    assert(!importedReview.cars[0].adequateForInterpretation);
    auto second=Build(120,false,0.5);
    auto changed=BuildReviewSnapshot(*second,2);
    assert(ValidateReviewSnapshot(changed));
    auto difference=CompareReviewSnapshots(view,changed,0);
    assert(difference.valid);
    assert(difference.comparableObservationWindows);
    assert(!difference.establishesFasterLap);
    assert(!difference.establishesPassingOrder);
    assert(!CompareReviewSnapshots(view,changed,6).valid);
    auto forged=view;
    forged.controlsLiveRace=true;
    assert(!ValidateReviewSnapshot(forged));
    forged=view;forged.cars[2].meanSpeedKmh=-1.0;
    assert(!ValidateReviewSnapshot(forged));
    forged=view;forged.cars[1].officialResultPositionKnown=true;
    assert(!ValidateReviewSnapshot(forged));
    forged=view;forged.sourceContentFingerprinted=false;
    assert(!ValidateReviewSnapshot(forged));
    assert(ReviewConfidenceName(ReviewConfidence::NoSource)[0]!='\0');
    assert(ReviewConfidenceName(ReviewConfidence::ImportedUntrusted)[0]!='\0');
}
