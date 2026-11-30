#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioSessionVerifier.h"
#include <cassert>
#include <memory>
using namespace latebrake::studio;
static std::unique_ptr<Session> Build(int count) {
    auto session=std::make_unique<Session>();
    for(int i=1;i<=count;++i)
        assert(session->Record(fixture::MakeFrame(i,i*0.05)));
    assert(session->Seal());
    return session;
}
int main() {
    auto missing=std::make_unique<Session>();
    auto missingReport=VerifyReplaySession(*missing);
    assert(!missingReport.complete);
    assert(!missingReport.consistent);
    assert(missingReport.fatals==1);
    assert(missingReport.At(0));
    assert(missingReport.At(0)->concern==VerificationConcern::UnsealedSession);
    assert(!VerificationConsistent(missingReport));
    auto native=Build(150);
    auto report=VerifyReplaySession(*native);
    assert(report.complete);
    assert(report.consistent);
    assert(report.exportReady);
    assert(report.allowedForNativeHud);
    assert(VerificationConsistent(report));
    assert(report.frames==150);
    assert(report.attempt==17);
    assert(report.revision==3);
    assert(report.sourceGaps==0);
    assert(report.issues==0);
    assert(report.digest.valid);
    assert(!report.provesUnrealOrigin);
    assert(!report.approvesOfficialRace);
    assert(!report.At(0));
    auto few=Build(5);
    auto shortReport=VerifyReplaySession(*few);
    assert(shortReport.complete);
    assert(shortReport.consistent);
    assert(shortReport.warnings>=1);
    assert(!shortReport.allowedForNativeHud);
    assert(shortReport.exportReady);
    assert(VerificationConsistent(shortReport));
    assert(shortReport.At(0)->concern==VerificationConcern::InsufficientCoverage);
    auto badPolicy=VerifyReplaySession(*native,-1.0);
    assert(!badPolicy.complete);
    assert(badPolicy.fatals>0);
    auto tooStrict=VerifyReplaySession(*native,10.0);
    assert(tooStrict.consistent);
    assert(tooStrict.warnings>=1);
    assert(!tooStrict.allowedForNativeHud);
    auto gaps=std::make_unique<Session>();
    for(int i=1;i<=100;++i) {
        auto frame=fixture::MakeFrame(i+i/20,i*0.05);
        assert(gaps->Record(frame));
    }
    assert(gaps->Seal());
    auto gapReport=VerifyReplaySession(*gaps);
    assert(gapReport.complete);
    assert(gapReport.consistent);
    assert(gapReport.sourceGaps==5);
    assert(gapReport.warnings>=1);
    assert(VerificationConsistent(gapReport));
    assert(gapReport.digest.sha256!=report.digest.sha256);
    auto imported=std::make_unique<Session>();
    for(int i=1;i<=40;++i)
        assert(imported->Record(fixture::MakeFrame(i,i*0.05)));
    assert(imported->Seal(true));
    auto importedReport=VerifyReplaySession(*imported);
    assert(importedReport.complete);
    assert(importedReport.consistent);
    assert(importedReport.exportReady);
    assert(!importedReport.allowedForNativeHud);
    assert(importedReport.digest.valid);
    for(std::size_t i=0;i<importedReport.issues;++i)
        assert(importedReport.At(i)->concern!=VerificationConcern::StaleReadout);
    assert(VerificationConcernName(VerificationConcern::SessionIdentity));
    assert(VerificationConcernName(VerificationConcern::FingerprintFailure));
    auto copied=report;
    copied.provesUnrealOrigin=true;
    assert(!VerificationConsistent(copied));
    copied=report;copied.findings[0].valid=true;copied.issues=1;
    copied.findings[0].modifiesOriginalSource=true;
    assert(!VerificationConsistent(copied));
    copied=report;copied.digest.valid=false;
    assert(!VerificationConsistent(copied));
}
