#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioEvidenceChanges.h"
#include <cassert>
#include <memory>

using namespace latebrake::studio;
static std::unique_ptr<Session> Prepare(int count,bool imported=false){
    auto s=std::make_unique<Session>();
    for(int i=1;i<=count;++i)
        assert(s->Record(fixture::MakeFrame(i,0.05*i)));
    assert(s->Seal(imported));
    return s;
}
int main(){
    auto source=Prepare(120);
    auto shortSource=Prepare(8);
    auto external=Prepare(120,true);
    auto same=CompareSessionEvidence(*source,*source);
    assert(ValidateEvidenceChanges(same));
    assert(same.count==0);
    assert(same.unchanged==EvidenceGateCount);
    assert(same.bothSourcesQualifiedForSummary);
    assert(!same.sourceAuthenticityEstablished);
    auto shortToLong=CompareSessionEvidence(*shortSource,*source);
    assert(ValidateEvidenceChanges(shortToLong));
    assert(shortToLong.improved>=1);
    assert(shortToLong.regressed==0);
    assert(shortToLong.count>=1);
    auto reverse=CompareSessionEvidence(*source,*shortSource);
    assert(ValidateEvidenceChanges(reverse));
    assert(reverse.improved==shortToLong.regressed);
    assert(reverse.regressed==shortToLong.improved);
    auto imported=CompareSessionEvidence(*source,*external);
    assert(ValidateEvidenceChanges(imported));
    assert(imported.count>=1);
    assert(imported.regressed>=1);
    assert(!imported.officialRaceResultsCompared);
    auto unsealed=std::make_unique<Session>();
    auto unqualified=CompareSessionEvidence(*unsealed,*source);
    assert(ValidateEvidenceChanges(unqualified));
    assert(!unqualified.bothSourcesQualifiedForSummary);
    auto forged=same;
    forged.officialRaceResultsCompared=true;
    assert(!ValidateEvidenceChanges(forged));
    forged=shortToLong;
    forged.changes[0].establishesDrivingSkill=true;
    assert(!ValidateEvidenceChanges(forged));
    forged=shortToLong;
    forged.unchanged=0;
    assert(!ValidateEvidenceChanges(forged));
    assert(EvidenceQualityRank(EvidenceGateResult::NotEvaluated)==0);
    assert(EvidenceQualityRank(EvidenceGateResult::Fail)==1);
    assert(EvidenceQualityRank(EvidenceGateResult::Warning)==2);
    assert(EvidenceQualityRank(EvidenceGateResult::Pass)==3);
}
