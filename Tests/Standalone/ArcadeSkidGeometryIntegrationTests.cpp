#include "Vehicles/ArcadeSkidRoadGeometry.h"
#include "Vehicles/ArcadeSkidProbeObservation.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>

namespace {
using namespace latebrake;
void Require(bool yes,const char* explanation) {
    if(!yes){std::cerr<<"skid integration: "<<explanation<<'\n';std::exit(EXIT_FAILURE);}
}
ArcadeSkidProbeObservation SampleOnRoad(int block,
    double x,double y,double lateral) {
    const auto geometry=PlannedCollisionBlock(block);
    return {true,block,static_cast<std::uint64_t>(block+400),
        {true,55.0,1.0},
        {x,y,geometry.Height+geometry.ScaleZ*50.0},
        {0,0,1},1300.0,lateral};
}
void ContactAndGeometryAgreeOnSameSource() {
    for(int road=1;road<=4;++road) {
        const auto block=PlannedCollisionBlock(road);
        auto observed=SampleOnRoad(road,block.Center.X,
            block.Center.Y,500);
        auto contact=MakeArcadeSkidProbeContact(observed);
        Require(contact.Supported && contact.PavedRoad,
            "all four actual asphalt slabs yield valid observed contact");
        Require(IsArcadeSkidRoadPoint(road,contact.Position,contact.Normal),
            "same physical component must satisfy road renderer");
        observed.HitPosition.Z+=0.3;
        Require(!MakeArcadeSkidProbeContact(observed).Supported,
            "height discontinuity rejects source adapter and renderer");
    }
}
void DifferentRoadBlocksNeverShareAnIdentity() {
    const auto south=SampleOnRoad(1,0,SouthY,700);
    auto north=SampleOnRoad(2,0,NorthY,700);
    Require(MakeArcadeSkidProbeContact(south).Supported &&
        MakeArcadeSkidProbeContact(north).Supported,
        "two independent proven original roads");
    Require(south.ComponentIdentity!=north.ComponentIdentity,
        "different physical component receipt keys");
    north.ComponentIdentity=south.ComponentIdentity;
    // Identity must originate from the caller's verified hit component;
    // this adapter cannot authenticate a forged token without Unreal.
    Require(MakeArcadeSkidProbeContact(north).Supported,
        "format checks do not claim source authenticity");
    Require(!IsArcadeSkidRoadPoint(1,north.HitPosition,north.HitNormal),
        "the road geometry still refuses cross-block spatial evidence");
}
void BoundedRandomizedHitsAndDecals() {
    std::mt19937 random(173781);
    std::uniform_real_distribution<double> t(-1000,1000);
    std::uniform_real_distribution<double> move(0.5,100);
    std::uniform_real_distribution<double> slip(-900,900);
    for(int i=0;i<12000;++i) {
        auto sample=SampleOnRoad(1,t(random),SouthY,slip(random));
        const auto converted=MakeArcadeSkidProbeContact(sample);
        Require(converted.Supported && converted.SurfaceKey!=0,
            "interior hit samples remain accepted");
        const auto end=SkidVector{
            sample.HitPosition.X+move(random),
            sample.HitPosition.Y,sample.HitPosition.Z};
        const auto strip=MakeSkidStrip(sample.HitPosition,end,
            sample.HitNormal,sample.HitNormal,
            static_cast<double>(i%11)/10.0);
        Require(strip.Valid && IsArcadeSkidStripInsideRoad(1,strip) &&
            IsRenderableSkidStrip(strip),
            "source-geometry and renderer approve bounded interior decals");
    }
}
void InvalidObservationsCannotBecomeGeometry() {
    auto source=SampleOnRoad(1,0,SouthY,800);
    const auto top=source.HitPosition.Z;
    for(double extra:{-100.0,-1.0,1.0,100.0,
        std::numeric_limits<double>::infinity()}) {
        source.HitPosition.Z=top+extra;
        const auto contact=MakeArcadeSkidProbeContact(source);
        Require(!contact.Supported,
            "invalid source elevation rejected before creating a decal");
    }
    source=SampleOnRoad(1,0,SouthY,800);
    source.VerifiedAsphaltComponent=false;
    Require(!MakeArcadeSkidProbeContact(source).Supported,
        "unverified source component cannot inherit a previous valid frame");
}
}
int main() {
    ContactAndGeometryAgreeOnSameSource();
    DifferentRoadBlocksNeverShareAnIdentity();
    BoundedRandomizedHitsAndDecals();
    InvalidObservationsCannotBecomeGeometry();
    std::cout<<"Original-source skid proof and geometry integration passed\n";
}
