#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioQuality.h"
#include <cassert>
using namespace latebrake::studio;
int main() {
    Timeline empty;
    auto absent=AnalyzeEvidence(empty);
    assert(!absent.valid);
    assert(absent.grade==QualityGrade::NoEvidence);
    assert(HasIssue(absent.issues,QualityIssue::InsufficientFrames));
    auto timeline=fixture::MakeTimeline(200);
    auto report=AnalyzeEvidence(timeline);
    assert(report.valid);
    assert(report.grade==QualityGrade::Strong);
    assert(report.frames==200);
    assert(report.frameGaps==0);
    assert(report.coverage==1.0);
    assert(report.cars[0].meanContactConfidence==1.0);
    assert(report.cars[0].maximumSpeedKmh>0.0);
    assert(HasIssue(report.issues,QualityIssue::SourceOnly));
    assert(HasIssue(report.issues,QualityIssue::CannotVerifyNativeEngine));
    assert(!report.authenticatedByEngine);
    assert(!report.officialResultsEligible);
    assert(!report.cars[0].officialPhysicalEvidence);
    const auto imported=AnalyzeEvidence(timeline,{},true);
    assert(imported.valid);
    assert(HasIssue(imported.issues,QualityIssue::ImportedArchive));
    auto limited=fixture::MakeTimeline(10);
    assert(AnalyzeEvidence(limited).grade==QualityGrade::Poor);
    auto policy=EvidencePolicy{};
    policy.provenanceTrusted=true;
    assert(!ValidEvidencePolicy(policy));
    assert(!AnalyzeEvidence(timeline,policy).valid);
    policy.provenanceTrusted=false;
    policy.maximumGapShare=1.0;
    assert(!ValidEvidencePolicy(policy));
}
