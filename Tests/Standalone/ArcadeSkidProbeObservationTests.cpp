#include "Vehicles/ArcadeSkidProbeObservation.h"
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {
using namespace latebrake;
void Require(bool ok,const char* why) {
    if(!ok){std::cerr<<"skid probe: "<<why<<'\n';std::exit(EXIT_FAILURE);}
}
ArcadeSkidProbeObservation Good() {
    const auto road=PlannedCollisionBlock(1);
    return {true,1,7249,{true,40.0,1.0},
        {road.Center.X,road.Center.Y,road.Height+road.ScaleZ*50.0},
        {0,0,1},1200.0,600.0};
}
void RealOriginalAsphaltContactPasses() {
    const auto sample=Good();
    const auto contact=MakeArcadeSkidProbeContact(sample);
    Require(contact.Supported && contact.PavedRoad,
        "actual verified WorldStatic asphalt probe eligible");
    Require(contact.SurfaceKey==sample.ComponentIdentity &&
        contact.Position.X==sample.HitPosition.X &&
        contact.Position.Y==sample.HitPosition.Y &&
        contact.Position.Z==sample.HitPosition.Z,
        "retains the exact authentic component identity and hit point");
    Require(contact.Normal.Z==1 &&
        contact.ForwardCmPerSecond==sample.ForwardCmPerSecond &&
        contact.LateralCmPerSecond==sample.LateralCmPerSecond,
        "retains raw measurable motion rather than inferred grip or slip");
    Require(contact.NormalLoadNewtons==0 && !contact.ModeledSlipAvailable &&
        contact.ModeledBrakingSlip==0,
        "arcade ray cannot invent physical load or brake-slip estimate");
}
void EveryMissingProvenancePieceFailsClosed() {
    for(int change=0;change<13;++change) {
        auto sample=Good();
        switch(change) {
        case 0:sample.VerifiedAsphaltComponent=false;break;
        case 1:sample.RoadBlock=0;break;
        case 2:sample.RoadBlock=2;break;
        case 3:sample.ComponentIdentity=0;break;
        case 4:sample.Ground.Hit=false;break;
        case 5:sample.Ground.DistanceCm=-1;break;
        case 6:sample.Ground.DistanceCm=116;break;
        case 7:sample.Ground.GroundNormalZ=0.5;break;
        case 8:sample.HitNormal={0,0,-1};break;
        case 9:sample.HitPosition.Y=0;break;
        case 10:sample.ForwardCmPerSecond=15001;break;
        case 11:sample.LateralCmPerSecond=-15001;break;
        case 12:sample.HitPosition.Z+=0.5;break;
        }
        const auto result=MakeArcadeSkidProbeContact(sample);
        Require(!result.Supported && !result.PavedRoad &&
            result.SurfaceKey==0 && result.NormalLoadNewtons==0,
            "every incomplete component or ground receipt rejected");
    }
}
void NonfiniteSensorInputsNeverReachRenderPipeline() {
    const double bads[]={std::numeric_limits<double>::quiet_NaN(),
        std::numeric_limits<double>::infinity(),
        -std::numeric_limits<double>::infinity()};
    for(double bad:bads)for(int field=0;field<7;++field) {
        auto sample=Good();
        switch(field) {
        case 0:sample.Ground.DistanceCm=bad;break;
        case 1:sample.Ground.GroundNormalZ=bad;break;
        case 2:sample.HitPosition.X=bad;break;
        case 3:sample.HitPosition.Y=bad;break;
        case 4:sample.HitNormal.Z=bad;break;
        case 5:sample.ForwardCmPerSecond=bad;break;
        default:sample.LateralCmPerSecond=bad;break;
        }
        Require(!MakeArcadeSkidProbeContact(sample).Supported,
            "nonfinite imported probe data must fail closed");
    }
}
void ContactOnlyCannotGrantPhysicalSkid() {
    SurfaceSkidTrail trail;
    SurfaceSkidFrame frame;
    frame.DrivingAllowed=true;
    frame.DeltaSeconds=0.05;
    frame.TeleportRevision=12;
    auto sample=Good();
    frame.Contacts[0]=MakeArcadeSkidProbeContact(sample);
    auto first=trail.Advance(frame);
    Require(first.Valid && first.Count==0,
        "a single source sample never produces a skid mark");
    sample.HitPosition.X+=60;
    frame.Contacts[0]=MakeArcadeSkidProbeContact(sample);
    auto second=trail.Advance(frame);
    Require(second.Valid && second.Count==0,
        "no fabricated normal load means no fake simulated slip decal");
    Require(frame.Contacts[0].NormalLoadNewtons==0 &&
        !frame.Contacts[0].ModeledSlipAvailable,
        "arcade probe remains observational through the sampler");
}
}
int main() {
    RealOriginalAsphaltContactPasses();
    EveryMissingProvenancePieceFailsClosed();
    NonfiniteSensorInputsNeverReachRenderPipeline();
    ContactOnlyCannotGrantPhysicalSkid();
    std::cout<<"Arcade ground-probe contact provenance tests passed\n";
}
