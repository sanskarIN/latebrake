#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioBundle.h"
#include <cassert>
#include <memory>
#include <span>
using namespace latebrake::studio;
int main() {
    Session s;
    const auto t=fixture::MakeTimeline(64);
    for(std::size_t i=0;i<t.Size();++i)assert(s.Record(*t.At(i)));
    assert(s.Seal());
    assert(s.Clips().Insert(t,0,1,20,0,"Start reel").accepted);
    assert(s.Clips().Insert(t,1,21,40,1,"Rival reel").accepted);
    assert(s.Notes().Add(t,31,0,AnnotationKind::DriverNote,
        "Observe right hand bend","corner",true));
    auto project=CreateProject(s,"Replay project");
    assert(project.has_value());
    StudioPreferences preferences;
    preferences.mapZoom=2.0;
    auto no=CreateStudioBundle(s,*project,preferences,{});
    assert(!no.receipt.valid&&no.receipt.failure==BundleFailure::NoConsent);
    PrivacyGate gate;
    assert(gate.Bind(s));
    PrivacyConsentRequest req;
    req.attempt=17;req.revision=3;req.promptSequence=1;
    req.scope=PrivacyScope::CompleteRawArchive;
    req.wallSeconds=100;
    req.locallyFocused=true;req.resultsMenuVisible=true;
    req.explicitAccept=true;req.nativeCapturedSource=true;
    assert(gate.Request(req).accepted);
    auto permit=gate.Consume(PrivacyScope::CompleteRawArchive,17,105);
    assert(permit.accepted);
    auto bundle=CreateStudioBundle(s,*project,preferences,permit);
    assert(bundle.receipt.valid&&bundle.receipt.archiveBytes>2000);
    assert(bundle.receipt.projectBytes>20);
    assert(bundle.receipt.preferencesBytes>20);
    assert(bundle.receipt.bytes==bundle.bytes.size());
    auto loaded=LoadStudioBundle(bundle.bytes);
    assert(loaded.receipt.valid&&loaded.receipt.imported);
    assert(loaded.session&&loaded.session->Imported());
    assert(loaded.project.clips.count==2);
    assert(loaded.project.annotations.count==1);
    assert(loaded.preferences.mapZoom==2.0);
    assert(!loaded.receipt.grantsAuthority&&!loaded.receipt.uploads);
    assert(loaded.session->Clips().Read().count==2);
    assert(!CreateStudioBundle(*loaded.session,loaded.project,
        loaded.preferences,permit).receipt.valid);
    auto corrupt=bundle.bytes;
    corrupt[BundleHeaderBytes+13]^=0x10;
    assert(LoadStudioBundle(corrupt).receipt.failure==BundleFailure::BadCrc);
    corrupt=bundle.bytes;
    corrupt.pop_back();
    assert(!LoadStudioBundle(corrupt).receipt.valid);
    corrupt=bundle.bytes;
    corrupt[0]='X';
    assert(LoadStudioBundle(corrupt).receipt.failure==BundleFailure::WrongMagic);
    assert(!LoadStudioBundle({}).receipt.valid);
    auto withoutPreferences=CreateStudioBundle(s,*project,preferences,permit,false);
    assert(withoutPreferences.receipt.valid);
    auto noPrefs=LoadStudioBundle(withoutPreferences.bytes);
    assert(noPrefs.receipt.valid&&noPrefs.receipt.preferencesBytes==0);
    assert(noPrefs.preferences.mapZoom==1.0);
    // The archive envelope must not silently inherit ArchiveWriter's
    // smaller single-capture allocation bound. A full ring plus editor
    // metadata is materially larger than a raw recording alone.
    auto full=std::make_unique<Session>();
    auto fullFrames=fixture::MakeTimeline(static_cast<int>(MaximumSamples));
    for(std::size_t i=0;i<fullFrames.Size();++i)
        assert(full->Record(*fullFrames.At(i)));
    assert(full->Seal());
    auto fullProject=CreateProject(*full,"Full ring project");
    assert(fullProject);
    auto big=CreateStudioBundle(*full,*fullProject,preferences,permit);
    assert(big.receipt.valid);
    assert(big.bytes.size()>MaximumArchiveBytes);
    auto recovered=LoadStudioBundle(big.bytes);
    assert(recovered.receipt.valid);
    assert(recovered.session->Frames().Size()==MaximumSamples);
    return 0;
}
