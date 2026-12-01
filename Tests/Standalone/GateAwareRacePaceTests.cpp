#include "Racing/GateAwareRacePace.h"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {
using namespace latebrake;
void Require(bool ok,const char* why) {
    if(!ok){std::cerr<<"gate pace: "<<why<<'\n';std::exit(EXIT_FAILURE);}
}
void CompleteLap(RaceProgress& race,double secondsPerGate) {
    for(int gate=0;gate<4;++gate) {
        race.Advance(secondsPerGate);
        Require(race.PassCheckpoint(gate),"ordered real gate");
    }
}
RaceProgress ReferenceRace() {
    RaceProgress race(4,3);
    CompleteLap(race,2.0);
    return race;
}
void ReferenceRequired() {
    RaceProgress race(4,3);
    Require(ProjectGateAwareRacePace(race).Status==GatePaceStatus::Unavailable,
        "no projection before physical fee-free lap");
    race.Advance(2);
    Require(race.PassCheckpoint(0),"first gate");
    Require(ProjectGateAwareRacePace(race).Status==GatePaceStatus::Unavailable,
        "incomplete lap cannot create synthetic reference");
    RaceProgress penaltyOnly(4,3);
    Require(penaltyOnly.AddTimePenalty(5),"real clock fee");
    CompleteLap(penaltyOnly,2);
    Require(ProjectGateAwareRacePace(penaltyOnly).Status==
        GatePaceStatus::Unavailable,"penalized reference cannot claim fee-free pace");
}
void ReferenceElapsedSource() {
    auto race=ReferenceRace();
    Require(race.GetCompletedLaps()==1,"source lap confirmed");
    Require(ProjectGateAwareRacePace(race).Status==GatePaceStatus::Unavailable,
        "no current-gate reference without accepted source prefix");
    race.Advance(2);
    Require(race.PassCheckpoint(0),"second lap accepted gate");
    race.Advance(1);
    const auto projected=ProjectGateAwareRacePace(race);
    Require(projected.Status==GatePaceStatus::Estimated,"reference pace eligible");
    Require(projected.ReferenceLapNumber==1 &&
        projected.CurrentLapNumber==2 && projected.NextGateIndex==1,
        "last accepted physical gate and lap identities");
    Require(projected.ReferenceLapSeconds==8 &&
        projected.ReferenceSectorSeconds==2 &&
        projected.CurrentSectorClockSeconds==1 &&
        projected.RemainingCurrentSectorSeconds==1,
        "source duration, not estimated chassis position");
    Require(projected.RemainingLaterSectorsSeconds==4 &&
        projected.RemainingLaterLapsSeconds==8 &&
        projected.EstimatedRemainingSeconds==13 &&
        projected.EstimatedFinishSeconds==24,
        "predicted finish always includes future laps");
    const double clockBefore=race.GetElapsedSeconds();
    (void)ProjectGateAwareRacePace(race);
    Require(race.GetElapsedSeconds()==clockBefore,"read-only projection");
}
void FeeProvenanceAndOverdue() {
    auto race=ReferenceRace();
    race.Advance(2);
    Require(race.PassCheckpoint(0),"gate");
    Require(race.AddTimePenalty(5),"real charged fee");
    race.Advance(1);
    const auto projected=ProjectGateAwareRacePace(race);
    Require(projected.Status==GatePaceStatus::Estimated &&
        projected.CurrentSectorFeeSeconds==5 &&
        projected.CurrentSectorDrivingClockSeconds==1 &&
        projected.EstimatedFinishSeconds>race.GetElapsedSeconds(),
        "penalty does not pretend vehicle drove for charged seconds");
    race.Advance(2);
    const auto overdue=ProjectGateAwareRacePace(race);
    Require(overdue.Status==GatePaceStatus::CurrentSectorOverdue &&
        overdue.CurrentSectorOverdueSeconds>=1 &&
        overdue.EstimatedFinishSeconds==0,
        "overdue sector cannot be presented as an ETA");
}
void FinishedAndCorruptTimeFailClosed() {
    RaceProgress race(4,1);
    CompleteLap(race,1.0);
    Require(race.IsFinished(),"actual one-lap event ended");
    Require(ProjectGateAwareRacePace(race).Status==GatePaceStatus::Unavailable,
        "finished event no provisional pace");
    auto running=ReferenceRace();
    running.Advance(std::numeric_limits<double>::infinity());
    Require(ProjectGateAwareRacePace(running).Status==
        GatePaceStatus::Unavailable,"invalid clock never creates pace");
}
void FastReferenceChangesOnlyAfterCompletedLap() {
    auto race=ReferenceRace();
    CompleteLap(race,1.0);
    Require(race.GetCompletedLaps()==2 && !race.IsFinished(),
        "only accepted full physical laps update the pace reference");
    race.Advance(0.5);
    Require(race.PassCheckpoint(0),"third-lap first real gate");
    race.Advance(0.1);
    const auto projection=ProjectGateAwareRacePace(race);
    Require(projection.Status==GatePaceStatus::Estimated &&
        projection.ReferenceLapNumber==2 &&
        projection.ReferenceLapSeconds==4.0 &&
        projection.CurrentLapNumber==3 &&
        projection.LapsRemaining==1 &&
        projection.RemainingLaterLapsSeconds==0.0,
        "the current best physical fee-free lap, not a synthetic sector ideal");
    // The third lap's first gate was already observed above. Complete only
    // the remaining ordered gates, never replay an accepted checkpoint.
    for(int gate=1;gate<4;++gate) {
        race.Advance(1.0);
        Require(race.PassCheckpoint(gate),"finish each remaining real gate");
    }
    Require(race.IsFinished() &&
        ProjectGateAwareRacePace(race).Status==GatePaceStatus::Unavailable,
        "finished event must not keep stale projected finish estimates");
}
void ZeroTimeAndIncompleteGateEvidence() {
    auto race=ReferenceRace();
    Require(race.PassCheckpoint(0),"zero-duration contact still passes real gate");
    Require(ProjectGateAwareRacePace(race).Status==GatePaceStatus::Unavailable,
        "zero-duration checkpoint cannot fabricate active sector evidence");
    race.Advance(1.0);
    Require(race.PassCheckpoint(1),"subsequent genuine gate");
    Require(ProjectGateAwareRacePace(race).Status==GatePaceStatus::Unavailable,
        "later good source cannot repair earlier missing gate provenance");
}
}
int main() {
    ReferenceRequired();
    ReferenceElapsedSource();
    FeeProvenanceAndOverdue();
    FinishedAndCorruptTimeFailClosed();
    FastReferenceChangesOnlyAfterCompletedLap();
    ZeroTimeAndIncompleteGateEvidence();
    std::cout<<"Source-only gate pace projection / fee guards passed\n";
}
