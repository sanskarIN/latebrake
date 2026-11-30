#include "Vehicles/ArcadeSkidRoadGeometry.h"
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>

namespace {
using namespace latebrake;
void Require(bool condition,const char* reason) {
    if(!condition){std::cerr<<"skid geometry: "<<reason<<'\n';std::exit(EXIT_FAILURE);}
}
SkidVector RoadNormal() {return {0,0,1};}
SkidVector SourcePoint(int block,double x,double y) {
    const auto slab=PlannedCollisionBlock(block);
    return {x,y,slab.Height+slab.ScaleZ*50.0};
}
SkidStrip SourceStrip(double x,double y,double length=70,double intensity=0.8) {
    const auto first=SourcePoint(1,x,y);
    const auto last=SourcePoint(1,x+length,y);
    return MakeSkidStrip(first,last,RoadNormal(),RoadNormal(),intensity);
}
void OnlyAuthoredAsphaltBlocks() {
    for(int block=-5;block<CircuitCollisionBlockCount+5;++block) {
        const bool expected=block>=1 && block<=4;
        Require(IsArcadeSkidAsphaltBlock(block)==expected,
            "only the original four authentic asphalt collision slabs");
    }
    for(int block=1;block<=4;++block) {
        const auto slab=PlannedCollisionBlock(block);
        Require(IsArcadeSkidRoadPoint(block,SourcePoint(block,
            slab.Center.X,slab.Center.Y),RoadNormal()),
            "actual center collision hit accepted on own authored asphalt");
    }
    const auto south=SourcePoint(1,0,SouthY);
    Require(!IsArcadeSkidRoadPoint(0,south,RoadNormal()),
        "underlying ground is not original asphalt road evidence");
    Require(!IsArcadeSkidRoadPoint(2,south,RoadNormal()),
        "another asphalt component cannot vouch for the source contact");
}
void NormalsAndThicknessFailClosed() {
    const auto asphalt=SourcePoint(1,0,SouthY);
    Require(IsArcadeSkidRoadPoint(1,asphalt,RoadNormal()),
        "authored road face within texture plane");
    for(double dz:{-1.0,-0.3,0.26,1.0}) {
        auto shifted=asphalt;shifted.Z+=dz;
        Require(!IsArcadeSkidRoadPoint(1,shifted,RoadNormal()),
            "renderer refuses unsupported vertical hit height");
    }
    Require(!IsArcadeSkidRoadPoint(1,asphalt,{0,0.5,0.8660254038}),
        "angled wall or bank is not flat original asphalt");
    Require(!IsArcadeSkidRoadPoint(1,asphalt,{0,0,0}),
        "invalid normal cannot establish road geometry");
    auto malformed=asphalt;
    malformed.X=std::numeric_limits<double>::infinity();
    Require(!IsArcadeSkidRoadPoint(1,malformed,RoadNormal()),
        "infinite contact never accepted");
    malformed=asphalt;
    malformed.Z=std::numeric_limits<double>::quiet_NaN();
    Require(!IsArcadeSkidRoadPoint(1,malformed,RoadNormal()),
        "NaN contact never accepted");
    const auto original=PlannedCollisionBlock(1);
    malformed=SourcePoint(1,original.Center.X+original.ScaleX*50.0-0.1,SouthY);
    Require(!IsArcadeSkidRoadPoint(1,malformed,RoadNormal()),
        "hit on unsupported edge is not strict interior road evidence");
}
void ValidDecalRemainsWithinOneSlab() {
    auto strip=SourceStrip(0,SouthY);
    Require(strip.Valid && IsRenderableSkidStrip(strip),
        "original sampled measured strip has valid orthonormal transform");
    Require(IsArcadeSkidStripInsideRoad(1,strip),
        "small strip fully contained in original asphalt slab");
    Require(!IsArcadeSkidStripInsideRoad(2,strip),
        "cannot bridge to unrelated north slab");
    Require(!IsArcadeSkidStripInsideRoad(0,strip),
        "ground plane is not sufficient");
    strip.Center.X=3995;
    Require(!IsArcadeSkidStripInsideRoad(1,strip),
        "decorative width and length must fit, not merely midpoint");
    strip=SourceStrip(0,SouthY);
    strip.Center.Z+=1;
    Require(!IsArcadeSkidStripInsideRoad(1,strip),
        "no suspended decal above road");
    strip=SourceStrip(0,SouthY);
    strip.Center.Z-=1;
    Require(!IsArcadeSkidStripInsideRoad(1,strip),
        "no buried decal below asphalt plane");
}
void RendererTransformIntegrity() {
    const auto original=SourceStrip(0,SouthY);
    Require(IsRenderableSkidStrip(original),"valid source transform");
    for(int property=0;property<11;++property) {
        auto s=original;
        switch(property) {
        case 0:s.Valid=false;break;
        case 1:s.Forward={0,0,0};break;
        case 2:s.Right=s.Forward;break;
        case 3:s.Up={0,0,-1};break;
        case 4:s.ThicknessCm=0.0;break;
        case 5:s.WidthCm=100.0;break;
        case 6:s.LengthCm=0.0;break;
        case 7:s.LengthCm=181.0;break;
        case 8:s.Intensity=std::numeric_limits<double>::infinity();break;
        case 9:s.Center.Y=std::numeric_limits<double>::quiet_NaN();break;
        case 10:s.Intensity=-0.01;break;
        }
        Require(!IsRenderableSkidStrip(s),
            "renderer rejects every corrupted source transform component");
    }
}
void RandomizedSafeSourceFootprints() {
    std::mt19937 generator(92713);
    std::uniform_real_distribution<double> x(-2500,2500);
    std::uniform_real_distribution<double> length(1,120);
    std::uniform_real_distribution<double> intensity(0,1);
    for(int i=0;i<5000;++i) {
        const auto strip=SourceStrip(x(generator),SouthY,length(generator),
            intensity(generator));
        Require(strip.Valid && IsRenderableSkidStrip(strip) &&
            IsArcadeSkidStripInsideRoad(1,strip),
            "bounded interior strip remains fully visible and admissible");
    }
}
void EveryRoadSlabEnforcesItsOwnHalfExtents() {
    for(int slab=1;slab<=4;++slab) {
        const auto block=PlannedCollisionBlock(slab);
        const auto inside=SourcePoint(slab,block.Center.X,block.Center.Y);
        Require(IsArcadeSkidRoadPoint(slab,inside,RoadNormal()),
            "center of each original asphalt piece is an eligible source hit");
        auto edge=inside;
        edge.X+=block.ScaleX*50.0-0.1;
        Require(!IsArcadeSkidRoadPoint(slab,edge,RoadNormal()),
            "each slab requires an inset from the world-space X edge");
        edge=inside;
        edge.Y-=block.ScaleY*50.0-0.1;
        Require(!IsArcadeSkidRoadPoint(slab,edge,RoadNormal()),
            "each slab requires an inset from the world-space Y edge");
        edge=inside;
        edge.X+=block.ScaleX*50.0-1.0;
        Require(IsArcadeSkidRoadPoint(slab,edge,RoadNormal()),
            "interior point independently uses source block dimensions");
        edge=inside;
        edge.Y+=block.ScaleY*50.0-1.0;
        Require(IsArcadeSkidRoadPoint(slab,edge,RoadNormal()),
            "interior orthogonal point accepted");
    }
}
}
int main() {
    OnlyAuthoredAsphaltBlocks();
    NormalsAndThicknessFailClosed();
    ValidDecalRemainsWithinOneSlab();
    RendererTransformIntegrity();
    RandomizedSafeSourceFootprints();
    EveryRoadSlabEnforcesItsOwnHalfExtents();
    std::cout<<"Original asphalt skid source and render geometry passed\n";
}
