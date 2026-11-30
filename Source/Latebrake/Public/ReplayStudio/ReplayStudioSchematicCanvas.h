#pragma once
#include "ReplayStudio/ReplayStudioTimeline.h"
#include "ReplayStudio/ReplayStudioCourse.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace latebrake::studio {

// Portable render instructions. A trusted Unreal renderer may draw them,
// but none of these commands can move physical bodies or award race results.
enum class SchematicPrimitive : std::uint8_t {
    Surface, TrackEdge, Trail, TrailFocus, TrafficLink,
    CarMarker, CarFocus, CarHeading, TextAnchor
};
inline constexpr std::size_t SchematicCommandCapacity=1800;

struct SchematicRect final {
    double x=0.0;
    double y=0.0;
    double width=0.0;
    double height=0.0;
    bool Valid() const noexcept {
        return Finite(x)&&Finite(y)&&Finite(width)&&Finite(height)&&
            width>0.0&&height>0.0&&width<=8192.0&&height<=8192.0&&
            std::abs(x)<1.0e6&&std::abs(y)<1.0e6;
    }
    bool Contains(double xValue,double yValue) const noexcept {
        return Valid()&&Finite(xValue)&&Finite(yValue)&&
            xValue>=x&&xValue<=x+width&&yValue>=y&&yValue<=y+height;
    }
};

struct SchematicXY final {double x=0.0,y=0.0;};
struct SchematicStroke final {
    bool valid=false;
    SchematicPrimitive kind=SchematicPrimitive::Trail;
    int slot=-1;
    SchematicXY first{},second{};
    double thickness=1.0;
    double alpha=1.0;
    bool officialEvidence=false;
};

struct SchematicMarker final {
    bool valid=false;
    int slot=-1;
    std::uint64_t actor=0;
    SchematicXY center{},nose{};
    double radius=0.0;
    double speedKmh=0.0;
    bool focus=false;
    bool physicalActorMoved=false;
};

struct SchematicCanvas final {
    SchematicCanvas():lines(SchematicCommandCapacity){}
    bool valid=false;
    SchematicRect viewport{};
    SchematicRect map{};
    double timestamp=0.0;
    std::uint64_t attempt=0;
    std::size_t strokes=0;
    std::size_t dropped=0;
    std::vector<SchematicStroke> lines;
    std::array<SchematicMarker,CarCount> markers{};
    std::size_t visibleCars=0;
    bool sourceOnly=true;
    bool collisionKnown=false;
    bool realTrackSurfaceProven=false;
    bool modifiesRace=false;
    const SchematicStroke* At(std::size_t index) const noexcept {
        return index<strokes?&lines[index]:nullptr;
    }
};

struct SchematicSettings final {
    double padding=20.0;
    double tailSeconds=2.0;
    std::size_t maxTailFrames=90;
    double markerRadius=5.0;
    double focusRadius=7.0;
    double markerHeadingCm=550.0;
    double trafficConnectorCm=1500.0;
    bool showTrails=true;
    bool showTrafficLinks=true;
    bool Valid() const noexcept {
        return Finite(padding)&&padding>=0.0&&padding<=150.0&&
            Finite(tailSeconds)&&tailSeconds>=0.0&&tailSeconds<=10.0&&
            maxTailFrames<=MaximumSamples&&Finite(markerRadius)&&
            markerRadius>=1.0&&markerRadius<=20.0&&
            Finite(focusRadius)&&focusRadius>=markerRadius&&
            focusRadius<=30.0&&Finite(markerHeadingCm)&&
            markerHeadingCm>=50.0&&markerHeadingCm<=1200.0&&
            Finite(trafficConnectorCm)&&trafficConnectorCm>=0.0&&
            trafficConnectorCm<=10000.0;
    }
};

inline SchematicXY ProjectSchematic(Point position,SchematicRect map) noexcept {
    // Fixed authored schematic extents, not inferred gate crossings.
    constexpr double HalfWidth=4200.0;
    constexpr double HalfHeight=3000.0;
    return {map.x+(position.x+HalfWidth)/(2.0*HalfWidth)*map.width,
            map.y+(HalfHeight-position.y)/(2.0*HalfHeight)*map.height};
}

// Liang-Barsky clipping protects all native draw operations, including
// tails from actors temporarily beyond the authored schematic extents.
inline bool ClipSchematicLine(SchematicRect clip,SchematicXY& first,
    SchematicXY& second) noexcept {
    if(!clip.Valid()||!Finite(first.x)||!Finite(first.y)||
       !Finite(second.x)||!Finite(second.y))return false;
    const double dx=second.x-first.x,dy=second.y-first.y;
    const std::array<double,4> p{{-dx,dx,-dy,dy}};
    const std::array<double,4> q{{first.x-clip.x,
        clip.x+clip.width-first.x,first.y-clip.y,
        clip.y+clip.height-first.y}};
    double low=0.0,high=1.0;
    for(std::size_t i=0;i<4;++i) {
        if(std::abs(p[i])<=1.0e-12){
            if(q[i]<0.0)return false;
            continue;
        }
        const double ratio=q[i]/p[i];
        if(p[i]<0.0)low=std::max(low,ratio);
        else high=std::min(high,ratio);
        if(low>high)return false;
    }
    const SchematicXY input=first;
    first={input.x+dx*low,input.y+dy*low};
    second={input.x+dx*high,input.y+dy*high};
    const auto close=[](double a,double b) noexcept {
        return std::abs(a-b)<=0.000001;
    };
    return (clip.Contains(first.x,first.y)||
        (close(first.x,clip.x)&&first.y>=clip.y&&first.y<=clip.y+clip.height))&&
        (clip.Contains(second.x,second.y)||
        (close(second.x,clip.x)&&second.y>=clip.y&&second.y<=clip.y+clip.height));
}

inline SchematicCanvas BuildSchematicCanvas(const Timeline& timeline,
    double seconds,int focus,SchematicRect viewport,
    SchematicSettings settings={}) noexcept {
    SchematicCanvas out;
    if(!timeline.HasPlayback()||!ValidSlot(focus)||!Finite(seconds)||
       !viewport.Valid()||!settings.Valid())return out;
    const double padding=settings.padding;
    if(viewport.width<=padding*2.0+10.0||
       viewport.height<=padding*2.0+10.0)return out;
    out.viewport=viewport;
    out.map={viewport.x+padding,viewport.y+padding,
        viewport.width-2.0*padding,viewport.height-2.0*padding};
    out.timestamp=seconds;
    auto present=timeline.Evaluate(seconds);
    if(!present.valid)return {};
    out.attempt=present.attempt;
    const auto push=[&](SchematicPrimitive kind,int slot,
        SchematicXY first,SchematicXY second,double thickness,
        double alpha) noexcept {
        if(!Finite(thickness)||thickness<=0||!Finite(alpha)||
           alpha<0.0||alpha>1.0)return;
        if(!ClipSchematicLine(out.map,first,second))return;
        SchematicStroke line;
        line.valid=true;
        line.kind=kind;
        line.slot=slot;
        line.first=first;
        line.second=second;
        line.thickness=thickness;
        line.alpha=alpha;
        if(out.strokes<SchematicCommandCapacity)
            out.lines[out.strokes++]=line;
        else ++out.dropped;
    };
    for(std::size_t i=0;i<ReferenceCircuitCorners.size();++i) {
        const auto& from=ReferenceCircuitCorners[i];
        const auto& to=ReferenceCircuitCorners[
            (i+1)%ReferenceCircuitCorners.size()];
        push(SchematicPrimitive::TrackEdge,-1,
            ProjectSchematic(from,out.map),ProjectSchematic(to,out.map),2.0,0.8);
    }
    if(settings.showTrails&&settings.tailSeconds>0.0&&settings.maxTailFrames>1) {
        std::size_t from=0;
        if(auto first=timeline.LowerBound(seconds-settings.tailSeconds))from=*first;
        const auto until=timeline.LowerBound(seconds);
        const std::size_t finish=until?std::min(timeline.Size(),*until+1):timeline.Size();
        if(finish>from) {
            if(finish-from>settings.maxTailFrames)
                from=finish-settings.maxTailFrames;
            const Frame* previous=nullptr;
            for(std::size_t index=from;index<finish;++index) {
                const auto* frame=timeline.At(index);
                if(!frame||frame->activeSeconds>seconds)break;
                if(previous) {
                    double alpha=0.2+0.5*(frame->activeSeconds-
                        (seconds-settings.tailSeconds))/std::max(0.01,settings.tailSeconds);
                    alpha=std::clamp(alpha,0.15,0.70);
                    for(std::size_t slot=0;slot<CarCount;++slot) {
                        const auto& a=previous->cars[slot];
                        const auto& b=frame->cars[slot];
                        if(a.actor!=b.actor||a.roadConfidence<0.8||b.roadConfidence<0.8)
                            continue;
                        push(static_cast<int>(slot)==focus?
                            SchematicPrimitive::TrailFocus:SchematicPrimitive::Trail,
                            static_cast<int>(slot),ProjectSchematic(a.position,out.map),
                            ProjectSchematic(b.position,out.map),
                            static_cast<int>(slot)==focus?2.5:1.0,alpha);
                    }
                }
                previous=frame;
            }
        }
    }
    for(std::size_t slot=0;slot<CarCount;++slot) {
        const auto& sample=present.cars[slot];
        const auto center=ProjectSchematic(sample.position,out.map);
        if(!out.map.Contains(center.x,center.y))continue;
        SchematicMarker marker;
        marker.valid=true;
        marker.slot=static_cast<int>(slot);
        marker.actor=sample.actor;
        marker.center=center;
        marker.radius=static_cast<int>(slot)==focus?
            settings.focusRadius:settings.markerRadius;
        marker.focus=static_cast<int>(slot)==focus;
        const Point forward{sample.position.x+
            std::cos(sample.headingRadians)*settings.markerHeadingCm,
            sample.position.y+std::sin(sample.headingRadians)*settings.markerHeadingCm,
            sample.position.z};
        auto heading=ProjectSchematic(forward,out.map);
        auto clippedCenter=center;
        if(ClipSchematicLine(out.map,clippedCenter,heading)){
            marker.nose=heading;
            push(SchematicPrimitive::CarHeading,static_cast<int>(slot),
                clippedCenter,heading,marker.focus?2.0:1.0,0.95);
        } else marker.nose=center;
        marker.speedKmh=SpeedKmh(Length(sample.velocity));
        out.markers[slot]=marker;
        ++out.visibleCars;
    }
    if(settings.showTrafficLinks) {
        for(std::size_t first=0;first<CarCount;++first) {
            if(!out.markers[first].valid)continue;
            for(std::size_t second=first+1;second<CarCount;++second) {
                if(!out.markers[second].valid)continue;
                const double gap=Distance(present.cars[first].position,
                    present.cars[second].position);
                if(gap<settings.trafficConnectorCm&&gap>0.0) {
                    push(SchematicPrimitive::TrafficLink,-1,
                        out.markers[first].center,out.markers[second].center,
                        0.75,0.4);
                }
            }
        }
    }
    out.valid=true;
    return out;
}

inline int HitSchematicCar(const SchematicCanvas& canvas,
    double x,double y,double radiusMultiplier=1.75) noexcept {
    if(!canvas.valid||!canvas.map.Contains(x,y)||
       !Finite(radiusMultiplier)||radiusMultiplier<1.0||radiusMultiplier>4.0)
        return -1;
    double best=std::numeric_limits<double>::infinity();
    int selected=-1;
    for(const auto& marker:canvas.markers) {
        if(!marker.valid)continue;
        const double dx=x-marker.center.x,dy=y-marker.center.y;
        const double distance=std::hypot(dx,dy);
        if(distance<=marker.radius*radiusMultiplier&&distance<best){
            best=distance;
            selected=marker.slot;
        }
    }
    return selected;
}

inline bool ValidateSchematicCanvas(const SchematicCanvas& canvas) noexcept {
    if(!canvas.valid||!canvas.viewport.Valid()||!canvas.map.Valid()||
       canvas.attempt==0||!Finite(canvas.timestamp)||canvas.timestamp<=0||
       canvas.strokes>SchematicCommandCapacity||canvas.visibleCars>CarCount||
       !canvas.sourceOnly||canvas.collisionKnown||
       canvas.realTrackSurfaceProven||canvas.modifiesRace)return false;
    for(std::size_t i=0;i<canvas.strokes;++i) {
        const auto& s=canvas.lines[i];
        if(!s.valid||!canvas.map.Contains(s.first.x,s.first.y)||
           !canvas.map.Contains(s.second.x,s.second.y)||
           !Finite(s.thickness)||s.thickness<=0||!Finite(s.alpha)||
           s.alpha<0.0||s.alpha>1.0||s.officialEvidence)return false;
    }
    std::size_t markers=0;
    for(std::size_t i=0;i<CarCount;++i) {
        const auto& m=canvas.markers[i];
        if(!m.valid)continue;
        ++markers;
        if(m.slot!=static_cast<int>(i)||m.actor==0||
           !canvas.map.Contains(m.center.x,m.center.y)||
           !Finite(m.radius)||m.radius<=0||!Finite(m.speedKmh)||
           m.speedKmh<0.0||m.physicalActorMoved)return false;
    }
    return markers==canvas.visibleCars;
}

} // namespace latebrake::studio
