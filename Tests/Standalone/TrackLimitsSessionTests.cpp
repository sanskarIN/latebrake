#include "Track/TrackLimitsSession.h"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {
using namespace latebrake;
void Require(bool ok,const char* why) {
    if(!ok){std::cerr<<"track session: "<<why<<'\n';std::exit(EXIT_FAILURE);}
}
TrackLimitsMotionSample ValidSample() {
    return {{0.0,-1300.0},0.0,36.0,0.0,0.05,
        {ChassisContactStatus::Full,4,100,true}};
}
void NoFabricatedTimeOrPenalties() {
    RaceProgress race(4,3);
    TrackLimitsSession session;
    auto sample=ValidSample();
    race.Advance(0.05);
    Require(session.Observe(race,sample,true,true)==TrackLimitsEvent::Suspended,
        "first source frame is baseline, not a verified violation");
    race.Advance(0.05);
    sample.Position.X+=50;
    Require(session.Observe(race,sample,true,true)==TrackLimitsEvent::None,
        "actual road motion never invents a violation");
    const auto report=session.Review(race,0);
    Require(report.Valid && report.Violations==0 && report.Penalties==0 &&
        report.TrackLimitsSeconds==0 && report.RecoveryCount==0,
        "review reconciles zero changes against actual clock authority");
    Require(race.GetTimePenaltyCount()==0 &&
        race.GetTotalPenaltySeconds()==0,
        "source-only review never spends race fees");
    Require(session.Notice(race.GetElapsedSeconds()).Event==TrackLimitsEvent::None,
        "no phantom event notice");
}
void SuspendRetainsRaceAuthority() {
    RaceProgress race(4,3);
    TrackLimitsSession session;
    auto sample=ValidSample();
    race.Advance(0.05);
    (void)session.Observe(race,sample,true,true);
    race.Advance(0.05);
    sample.Position.X+=50;
    (void)session.Observe(race,sample,true,true);
    Require(session.Review(race,0).Valid,"accepted source observation");
    session.Suspend();
    Require(session.Observe(race,sample,false,true)==TrackLimitsEvent::Suspended,
        "missing active-clock evidence explicitly suspends observation");
    Require(race.GetTotalPenaltySeconds()==0 && race.GetTimePenaltyCount()==0,
        "pause cannot create a penalty");
}
void RefuseInventedAttribution() {
    RaceProgress race(4,3);
    TrackLimitsSession session;
    Require(!session.Review(race,1).Valid,
        "missing source exposure cannot be claimed as recovery history");
    auto sample=ValidSample();
    race.Advance(0.05);(void)session.Observe(race,sample,true,true);
    race.Advance(0.05);sample.Position.X+=50;
    (void)session.Observe(race,sample,true,true);
    Require(!session.Review(race,1).Valid,
        "missing recovered penalty count fails closed");
    Require(race.AddTimePenalty(5.0),"actual race penalty through authoritative clock");
    auto validated=session.Review(race,1);
    Require(validated.Valid && validated.RecoveryCount==1 &&
        validated.RecoverySeconds>=5.0,
        "source report only attributes an actual existing race fee");
    Require(!session.Review(race,0).Valid,
        "foreign or unaccounted charge cannot appear as track fee");
}
void ClockGapsRequireFreshContinuity() {
    RaceProgress race(4,3);
    TrackLimitsSession session;
    auto sample=ValidSample();
    race.Advance(0.05);
    Require(session.Observe(race,sample,true,true)==TrackLimitsEvent::Suspended,
        "first active source frame is only baseline");
    race.Advance(0.05);
    sample.Position.X+=50;
    Require(session.Observe(race,sample,true,true)==TrackLimitsEvent::None,
        "verified on-road motion is advisory only");
    race.Advance(0.05);
    sample.Position.X+=50;
    Require(session.Observe(race,sample,false,true)==TrackLimitsEvent::Suspended,
        "absent active-clock receipt breaks continuous movement review");
    race.Advance(0.05);
    sample.Position.X+=50;
    Require(session.Observe(race,sample,true,true)==TrackLimitsEvent::Suspended,
        "first source sample after suspension re-arms baseline");
    race.Advance(0.05);
    sample.Position.X+=50;
    Require(session.Observe(race,sample,true,true)==TrackLimitsEvent::None,
        "only subsequent fresh interval is evaluated");
    Require(race.GetTimePenaltyCount()==0 && race.GetTotalPenaltySeconds()==0,
        "pause and gap never generate fake track-limit charges");
    const auto review=session.Review(race,0);
    Require(review.Valid && review.Penalties==0 &&
        review.TrackLimitsSeconds==0,
        "source review cannot rewrite the authoritative clock");
}
void InvalidGroundEvidenceCannotCreateExposure() {
    RaceProgress race(4,3);
    TrackLimitsSession session;
    auto sample=ValidSample();
    race.Advance(0.05);
    (void)session.Observe(race,sample,true,true);
    race.Advance(0.05);
    sample.Position.X+=50;
    (void)session.Observe(race,sample,true,true);
    sample.Ground={ChassisContactStatus::Airborne,0,0,true};
    race.Advance(0.05);
    sample.Position.X+=50;
    Require(session.Observe(race,sample,true,true)==TrackLimitsEvent::Suspended,
        "unsupported chassis never counts as a moving pavement violation");
    Require(race.GetTimePenaltyCount()==0 &&
        session.Review(race,0).Penalties==0,
        "airborne condition cannot fabricate time penalties");
}
}
int main() {
    NoFabricatedTimeOrPenalties();
    SuspendRetainsRaceAuthority();
    RefuseInventedAttribution();
    ClockGapsRequireFreshContinuity();
    InvalidGroundEvidenceCannotCreateExposure();
    std::cout<<"Source-only track limit session integrity tests passed\n";
}
