#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioSchematicCanvas.h"
#include <cassert>
#include <cmath>
#include <limits>
#include <random>

using namespace latebrake::studio;
static Timeline Make(int n) {
    Timeline t;
    for(int i=1;i<=n;++i)
        assert(t.Record(fixture::MakeFrame(i,i*0.05)).accepted);
    return t;
}
int main() {
    SchematicXY a{-10,5},b{20,5};
    SchematicRect rect{0,0,10,10};
    assert(ClipSchematicLine(rect,a,b));
    assert(a.x>=0&&b.x<=10);
    a={-10,-10};b={-5,-5};
    assert(!ClipSchematicLine(rect,a,b));
    a={5,5};b={5,5};
    assert(ClipSchematicLine(rect,a,b));
    a={0,-10};b={0,20};
    assert(ClipSchematicLine(rect,a,b));
    a={std::numeric_limits<double>::quiet_NaN(),1};b={3,3};
    assert(!ClipSchematicLine(rect,a,b));
    auto timeline=Make(120);
    assert(!BuildSchematicCanvas(timeline,1.0,-1,{0,0,900,640}).valid);
    assert(!BuildSchematicCanvas(timeline,1.0,6,{0,0,900,640}).valid);
    assert(!BuildSchematicCanvas(timeline,0.0,0,{0,0,900,640}).valid);
    assert(!BuildSchematicCanvas(timeline,1.0,0,{0,0,40,40}).valid);
    auto canvas=BuildSchematicCanvas(timeline,3.5,0,{12,30,900,640});
    assert(canvas.valid);
    assert(canvas.sourceOnly);
    assert(!canvas.modifiesRace);
    assert(ValidateSchematicCanvas(canvas));
    assert(canvas.visibleCars==6);
    assert(canvas.strokes>10);
    int trailCount=0,trackCount=0,trafficCount=0,headCount=0;
    for(std::size_t i=0;i<canvas.strokes;++i) {
        const auto& line=*canvas.At(i);
        if(line.kind==SchematicPrimitive::Trail||
           line.kind==SchematicPrimitive::TrailFocus)++trailCount;
        if(line.kind==SchematicPrimitive::TrackEdge)++trackCount;
        if(line.kind==SchematicPrimitive::TrafficLink)++trafficCount;
        if(line.kind==SchematicPrimitive::CarHeading)++headCount;
    }
    assert(trailCount>0);
    assert(trackCount==4);
    assert(headCount==6);
    assert(trafficCount<=15);
    for(std::size_t i=0;i<CarCount;++i) {
        const auto& marker=canvas.markers[i];
        assert(marker.valid);
        assert(marker.slot==static_cast<int>(i));
        assert(HitSchematicCar(canvas,marker.center.x,marker.center.y)>=0);
        assert(marker.speedKmh>=0.0);
        assert(!marker.physicalActorMoved);
    }
    assert(HitSchematicCar(canvas,-99,-99)==-1);
    assert(HitSchematicCar(canvas,canvas.map.x,canvas.map.y,0.5)==-1);
    SchematicSettings noTrails;
    noTrails.showTrails=false;
    noTrails.showTrafficLinks=false;
    auto clean=BuildSchematicCanvas(timeline,3.0,3,{0,0,900,700},noTrails);
    assert(ValidateSchematicCanvas(clean));
    assert(clean.strokes<=10);
    auto invalid=noTrails;invalid.maxTailFrames=MaximumSamples+1;
    assert(!BuildSchematicCanvas(timeline,3.0,0,{0,0,900,700},invalid).valid);
    auto bad=canvas;
    bad.modifiesRace=true;
    assert(!ValidateSchematicCanvas(bad));
    bad=canvas;bad.lines[0].first.x=1.0e7;
    assert(!ValidateSchematicCanvas(bad));
    bad=canvas;bad.markers[0].physicalActorMoved=true;
    assert(!ValidateSchematicCanvas(bad));
    std::mt19937 random(20261128);
    for(int i=0;i<1500;++i) {
        SchematicRect view{0,0,360.0+static_cast<double>(random()%2500),
            280.0+static_cast<double>(random()%1200)};
        auto image=BuildSchematicCanvas(timeline,
            0.1+static_cast<double>(random()%500)/100.0,
            static_cast<int>(random()%6),view);
        assert(image.valid);
        assert(ValidateSchematicCanvas(image));
        for(std::size_t line=0;line<image.strokes;++line) {
            assert(image.map.Contains(image.At(line)->first.x,image.At(line)->first.y));
            assert(image.map.Contains(image.At(line)->second.x,image.At(line)->second.y));
        }
    }
}
