#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioPracticePlan.h"
#include <cassert>
#include <cmath>
#include <limits>
#include <memory>
#include <random>

using namespace latebrake::studio;

static std::unique_ptr<Session> Prepare(std::size_t count,bool imported=false) {
    auto session=std::make_unique<Session>();
    for(std::size_t i=1;i<=count;++i) {
        auto frame=fixture::MakeFrame(static_cast<int>(i),i*0.05);
        if(i%20>=2&&i%20<=11)frame.cars[0].brake=0.7;
        if(i%20>=2&&i%20<=11)frame.cars[0].throttle=0.65;
        assert(session->Record(frame));
    }
    assert(session->Seal(imported));
    return session;
}

int main() {
    auto empty=std::make_unique<Session>();
    assert(!BuildPracticePlan(*empty,0).valid);
    assert(!BuildPracticePlan(*empty,-1).valid);
    auto shortSession=Prepare(8);
    auto small=BuildPracticePlan(*shortSession,0);
    assert(small.valid);
    assert(!small.qualifiedEvidence);
    assert(small.count==1);
    assert(small.At(0)->focus==PracticeFocus::InspectSampleCoverage);
    assert(ValidatePracticePlan(small));
    auto longSession=Prepare(120);
    const auto plan=BuildPracticePlan(*longSession,0);
    assert(plan.valid);
    assert(plan.qualifiedEvidence);
    assert(plan.count>=2);
    assert(ValidatePracticePlan(plan));
    assert(plan.At(0));
    assert(plan.At(0)->priority>=plan.At(plan.count-1)->priority);
    bool sawInputs=false;
    for(std::size_t i=0;i<plan.count;++i) {
        const auto& goal=*plan.At(i);
        assert(ValidPracticeGoal(goal));
        assert(goal.attempt==17);
        assert(goal.slot==0);
        assert(goal.evidenceFrames>0);
        assert(goal.sourceFrame>0);
        assert(goal.canInspectSource);
        assert(goal.title[0]!='\0');
        assert(goal.hint[0]!='\0');
        assert(!goal.prescribesUnsafeDriving);
        assert(!goal.officialLapVerdict);
        assert(!goal.altersVehicleSetup);
        assert(!goal.altersRaceRewards);
        if(goal.focus==PracticeFocus::ReviewRecordedInputs)sawInputs=true;
    }
    assert(sawInputs);
    assert(!plan.At(plan.count));
    assert(!plan.changesProgression&&!plan.changesRaceClock&&!plan.controlsPawn);
    for(int slot=0;slot<6;++slot) {
        auto slotPlan=BuildPracticePlan(*longSession,slot);
        assert(ValidatePracticePlan(slotPlan));
        assert(slotPlan.focusSlot==slot);
        for(std::size_t i=0;i<slotPlan.count;++i)
            assert(slotPlan.At(i)->slot==slot);
    }
    auto imported=Prepare(120,true);
    auto importedPlan=BuildPracticePlan(*imported,0);
    assert(ValidatePracticePlan(importedPlan));
    assert(!importedPlan.qualifiedEvidence);
    assert(importedPlan.count==1);
    assert(importedPlan.At(0)->focus==PracticeFocus::InspectSampleCoverage);
    auto invalidSettings=PracticePlanSettings{};
    invalidSettings.minimumReliableSeconds=std::numeric_limits<double>::quiet_NaN();
    assert(!BuildPracticePlan(*longSession,0,invalidSettings).valid);
    invalidSettings={};invalidSettings.minimumReliableFrames=MaximumSamples+1;
    assert(!BuildPracticePlan(*longSession,0,invalidSettings).valid);
    invalidSettings={};invalidSettings.minimumConfidence=0.5;
    assert(!BuildPracticePlan(*longSession,0,invalidSettings).valid);
    auto forged=plan;
    forged.goals[0].officialLapVerdict=true;
    assert(!ValidatePracticePlan(forged));
    forged=plan;forged.goals[0].attempt=999;
    assert(!ValidatePracticePlan(forged));
    forged=plan;forged.changesRaceClock=true;
    assert(!ValidatePracticePlan(forged));
    forged=plan;forged.count=MaximumPracticeGoals+1;
    assert(!ValidatePracticePlan(forged));
    auto conservative=PracticePlanSettings{};
    conservative.minimumReliableSeconds=7.0;
    assert(ValidatePracticePlan(BuildPracticePlan(*longSession,0,conservative)));
    auto conservativeResult=BuildPracticePlan(*longSession,0,conservative);
    assert(!conservativeResult.qualifiedEvidence);
    assert(conservativeResult.count==1);
    std::mt19937 gen(7165);
    for(int i=0;i<1000;++i) {
        auto settings=PracticePlanSettings{};
        settings.minimumReliableSeconds=0.5+(gen()%595)/10.0;
        settings.minimumReliableFrames=10+gen()%MaximumSamples;
        if(!settings.Valid())continue;
        auto sampled=BuildPracticePlan(*longSession,static_cast<int>(gen()%6),settings);
        assert(ValidatePracticePlan(sampled));
        assert(sampled.count<=MaximumPracticeGoals);
    }
}
