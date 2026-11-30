#include "Racing/PitServiceJournal.h"
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {
using namespace latebrake;
void Require(bool ok,const char* why) {
    if(!ok){std::cerr<<"pit receipt: "<<why<<'\n';std::exit(EXIT_FAILURE);}
}
PitVehicleCondition Before() {return {0.5,0.4,0.2,0.3};}
PitVehicleCondition After() {return {0.25,0.1,0.7,0.1};}
void ValidReceiptsAndActualCount() {
    PitServiceJournal journal;
    Require(!journal.Review(0).Valid,"no invented service on empty journal");
    Require(journal.RecordCompleted(1,1,12.0,Before(),After()),"real first receipt");
    Require(journal.RetainedCount()==1,"real retained count");
    auto first=journal.GetRecent(0);
    Require(first.Stop==1 && first.Lap==1 && first.RaceSeconds==12,
        "source identity and exact clock stored");
    Require(std::abs(first.DamageRestored-0.25)<1e-9 &&
        std::abs(first.WearRemoved-0.3)<1e-9 &&
        std::abs(first.ChargeRestored-0.5)<1e-9 &&
        std::abs(first.BoostHeatRemoved-0.2)<1e-9,
        "conservative comparison of before and after actual observations");
    Require(!journal.Review(0).Valid && !journal.Review(2).Valid,
        "no complete history until actual service count agrees");
    auto reviewed=journal.Review(1);
    Require(reviewed.Valid && reviewed.Count==1,"explicit actual count agreement");
    Require(journal.GetRecent(1).Stop==0 &&
        journal.GetRecent(-1).Stop==0,"invalid retention index cannot return receipt");
}
void BoundedRingRetainsNewestEight() {
    PitServiceJournal journal;
    for(int stop=1;stop<=12;++stop)
        Require(journal.RecordCompleted(stop,stop,stop*10.0,Before(),After()),
            "source finite receipt sequence");
    Require(journal.RetainedCount()==PitServiceJournal::Capacity,
        "bounded ring cannot grow without limit");
    Require(journal.GetRecent(0).Stop==12 && journal.GetRecent(7).Stop==5,
        "ring retains last eight with newest first");
    Require(journal.GetRecent(8).Stop==0,"no overread into overwritten record");
    const auto review=journal.Review(12);
    Require(review.Valid && review.Count==12 &&
        std::abs(review.DamageRestored-12.0*0.25)<1e-9,
        "summary retains complete history despite bounded individual receipts");
    journal.Reset();
    Require(journal.RetainedCount()==0 && !journal.Review(12).Valid,
        "fresh event does not inherit previous receipts");
}
void FailClosedOnTampering() {
    const double nan=std::numeric_limits<double>::quiet_NaN();
    for(int failure=0;failure<9;++failure) {
        PitServiceJournal journal;
        auto before=Before(),after=After();
        int stop=1,lap=1;
        double clock=1.0;
        switch(failure) {
        case 0:stop=2;break;
        case 1:lap=0;break;
        case 2:clock=nan;break;
        case 3:before.Damage=nan;break;
        case 4:after.Wear=0.8;break;
        case 5:after.Charge=0.1;break;
        case 6:after.BoostHeat=0.6;break;
        case 7:after.Damage=1.0;break;
        case 8:before.Wear=-0.01;break;
        }
        Require(!journal.RecordCompleted(stop,lap,clock,before,after),
            "invalid pre/post service source refused");
        Require(!journal.Review(0).Valid && journal.RetainedCount()==0,
            "incomplete audit cannot claim success");
        Require(!journal.RecordCompleted(1,1,2,Before(),After()),
            "poisoned history cannot resume silently");
    }
}
void OrderedClockAndStopValidation() {
    PitServiceJournal journal;
    Require(journal.RecordCompleted(1,1,20,Before(),After()),"first stop");
    Require(!journal.RecordCompleted(2,0,21,Before(),After()),
        "lap cannot move backwards");
    Require(!journal.Review(1).Valid,"rejected input marks whole attempt incomplete");
    PitServiceJournal second;
    Require(second.RecordCompleted(1,1,20,Before(),After()),"first stop again");
    Require(!second.RecordCompleted(2,1,20,Before(),After()),
        "strictly increasing official race clock");
    Require(!second.Review(1).Valid,"identical clock cannot be claimed as second stop");
}
void FullCapacityAndLastStopGuard() {
    PitServiceJournal journal;
    for(int stop=1;stop<=PitServiceJournal::StopLimit;++stop) {
        const double clock=static_cast<double>(stop)*0.25;
        Require(journal.RecordCompleted(stop,1,clock,Before(),After()),
            "all bounded receipts remain ordered before maximum capacity");
    }
    const auto full=journal.Review(PitServiceJournal::StopLimit);
    Require(full.Valid && full.Count==PitServiceJournal::StopLimit &&
        journal.RetainedCount()==PitServiceJournal::Capacity,
        "streaming summary retains provenance while only eight receipts remain");
    Require(journal.GetRecent(0).Stop==PitServiceJournal::StopLimit,
        "last physical service identity retained");
    Require(journal.GetRecent(PitServiceJournal::Capacity-1).Stop==
        PitServiceJournal::StopLimit-PitServiceJournal::Capacity+1,
        "bounded ring stores exact recent source identities");
    Require(!journal.RecordCompleted(PitServiceJournal::StopLimit+1,1,10000,
        Before(),After()),"receipt cap is not permission for unlimited service");
    Require(!journal.Review(PitServiceJournal::StopLimit).Valid &&
        journal.RetainedCount()==0,
        "overflow revokes complete review rather than retaining stale success");
    journal.Reset();
    Require(journal.RecordCompleted(1,1,1,Before(),After()) &&
        journal.Review(1).Valid,"reset opens only a new bounded attempt");
}
void ContradictoryActualClockOrCountsNeverValidate() {
    PitServiceJournal journal;
    Require(journal.RecordCompleted(1,1,2,Before(),After()),"one source receipt");
    for(int count:{-1,0,2,1000})
        Require(!journal.Review(count).Valid,
            "current authoritative service count must exactly match ledger");
    auto invalid=After();
    invalid.Damage=std::numeric_limits<double>::infinity();
    Require(!journal.RecordCompleted(2,1,3,Before(),invalid),
        "infinite repair fraction is rejected");
    Require(journal.GetRecent(0).Stop==0 && !journal.Review(1).Valid,
        "an attempted forged receipt poisons full claim until reset");
}
}
int main(){
    ValidReceiptsAndActualCount();
    BoundedRingRetainsNewestEight();
    FailClosedOnTampering();
    OrderedClockAndStopValidation();
    FullCapacityAndLastStopGuard();
    ContradictoryActualClockOrCountsNeverValidate();
    std::cout<<"Offline pit source receipt and integrity checks passed\n";
}
