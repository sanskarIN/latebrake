#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioEvidenceChecklist.h"
#include <cassert>
#include <memory>

using namespace latebrake::studio;
static std::unique_ptr<Session> Prepare(int frames,bool imported=false) {
    auto s=std::make_unique<Session>();
    for(int i=1;i<=frames;++i)
        assert(s->Record(fixture::MakeFrame(i,i*0.05)));
    assert(s->Seal(imported));
    return s;
}
int main(){
    auto empty=std::make_unique<Session>();
    auto unavailable=BuildEvidenceChecklist(*empty);
    assert(ValidateEvidenceChecklist(unavailable));
    assert(unavailable.failures>0);
    assert(!unavailable.canShowReadOnlySummary);
    auto full=Prepare(120);
    auto report=BuildEvidenceChecklist(*full);
    assert(ValidateEvidenceChecklist(report));
    assert(report.count==EvidenceGateCount);
    assert(report.attempt==17);
    assert(report.failures==0);
    assert(report.passes>=10);
    assert(report.notEvaluated==2);
    assert(report.canShowReadOnlySummary);
    for(std::size_t i=0;i<report.count;++i){
        const auto& row=*report.At(i);
        assert(ValidGateRow(row));
        assert(row.title[0]!='\0');
        assert(row.explanation[0]!='\0');
        assert(row.supportingFrames==120);
        assert(!row.modifiesSource);
        if(row.isNativeQualification)
            assert(row.result==EvidenceGateResult::NotEvaluated);
    }
    assert(!report.At(EvidenceGateCount));
    auto imported=Prepare(120,true);
    auto importedChecklist=BuildEvidenceChecklist(*imported);
    assert(ValidateEvidenceChecklist(importedChecklist));
    assert(importedChecklist.warnings>=1);
    assert(!importedChecklist.authorizesOfficialResults);
    auto shortRun=Prepare(8);
    auto shortList=BuildEvidenceChecklist(*shortRun);
    assert(ValidateEvidenceChecklist(shortList));
    assert(shortList.warnings>=1);
    assert(shortList.notEvaluated==2);
    auto forged=report;
    forged.rows[11].result=EvidenceGateResult::Pass;
    assert(!ValidateEvidenceChecklist(forged));
    forged=report;forged.authorizesOfficialResults=true;
    assert(!ValidateEvidenceChecklist(forged));
    forged=report;forged.rows[2].modifiesSource=true;
    assert(!ValidateEvidenceChecklist(forged));
    forged=report;forged.count=12;
    assert(!ValidateEvidenceChecklist(forged));
    assert(EvidenceGateTitle(EvidenceGate::MonotonicFrames)[0]!='\0');
    assert(EvidenceGateExplanation(EvidenceGate::NativeGameplayTest)[0]!='\0');
}
