#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioPrivacyGate.h"
#include <cassert>
#include <cmath>
#include <limits>
using namespace latebrake::studio;
int main() {
    Session s;
    auto timeline=fixture::MakeTimeline(20);
    for(std::size_t i=0;i<timeline.Size();++i)
        assert(s.Record(*timeline.At(i)));
    assert(s.Seal());
    PrivacyGate gate;
    assert(gate.Bind(s));
    PrivacyConsentRequest request;
    request.attempt=17;request.revision=3;
    request.promptSequence=1;request.wallSeconds=100.0;
    request.scope=PrivacyScope::CompleteRawCsv;
    request.locallyFocused=true;
    request.resultsMenuVisible=true;
    request.explicitAccept=true;
    request.nativeCapturedSource=true;
    auto permit=gate.Request(request);
    assert(permit.accepted&&!permit.modifiedGame);
    assert(gate.CurrentPermit().valid);
    assert(!gate.CurrentPermit().canUpload);
    assert(!gate.CurrentPermit().persistsAcrossSessions);
    assert(!gate.Request(request).accepted);
    auto no=gate.Consume(PrivacyScope::RawActorIds,17,105.0);
    assert(!no.accepted&&no.reason==PrivacyReject::MissingFields);
    auto receipt=gate.Consume(PrivacyScope::CompleteRawCsv,17,105.0);
    assert(receipt.accepted);
    auto policy=PolicyForCsvPermit(receipt);
    assert(policy.explicitlyAllowRawLocations);
    assert(policy.explicitlyAllowActorIds);
    assert(FormatReplayCsv(timeline,policy).valid);
    assert(!gate.Consume(PrivacyScope::CompleteRawCsv,17,106.0).accepted);
    request.promptSequence=2;
    request.scope=PrivacyScope::CompleteRawArchive;
    permit=gate.Request(request);
    assert(permit.accepted);
    receipt=gate.Consume(PrivacyScope::CompleteRawArchive,17,129.0);
    assert(receipt.accepted);
    auto archivePolicy=PolicyForArchivePermit(receipt);
    assert(ValidArchivePolicy(archivePolicy));
    request.promptSequence=3;request.wallSeconds=200.0;
    assert(gate.Request(request).accepted);
    assert(gate.Consume(PrivacyScope::CompleteRawArchive,17,231.0).reason==
        PrivacyReject::Expired);
    request.promptSequence=4;request.explicitAccept=false;
    assert(gate.Request(request).reason==PrivacyReject::UserDeclined);
    request.explicitAccept=true;
    request.locallyFocused=false;
    assert(gate.Request(request).reason==PrivacyReject::Unfocused);
    request.locallyFocused=true;request.imported=true;
    assert(gate.Request(request).reason==PrivacyReject::ImportedSource);
    request.imported=false;request.nativeCapturedSource=false;
    assert(gate.Request(request).reason==PrivacyReject::ImportedSource);
    request.nativeCapturedSource=true;
    assert(gate.Request(request).accepted);
    gate.OnFocusLost();
    assert(!gate.Consume(PrivacyScope::CompleteRawArchive,17,201.0).accepted);
    assert(gate.Approvals()==4);
    assert(gate.Denials()>=5);
    gate.OnRestart();
    assert(!gate.Bind(Session{}));
    assert(!gate.CurrentPermit().valid);
    return 0;
}
