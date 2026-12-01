#pragma once
#include "ReplayStudio/ReplayStudioClips.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace latebrake::studio {

struct Rect final {
    double x=0.0;
    double y=0.0;
    double width=0.0;
    double height=0.0;
    bool Valid() const noexcept {
        return Finite(x)&&Finite(y)&&Finite(width)&&Finite(height) &&
            width>0.0&&height>0.0 && x>=0.0&&y>=0.0;
    }
    bool Contains(double px,double py) const noexcept {
        return Valid()&&Finite(px)&&Finite(py) &&
            px>=x&&px<=x+width&&py>=y&&py<=y+height;
    }
    double Right() const noexcept {return x+width;}
    double Bottom() const noexcept {return y+height;}
    bool Within(const Rect& parent) const noexcept {
        return Valid()&&parent.Valid()&&x>=parent.x&&y>=parent.y&&
            Right()<=parent.Right() && Bottom()<=parent.Bottom();
    }
    bool Overlaps(const Rect& b) const noexcept {
        return Valid()&&b.Valid()&&x<b.Right()&&Right()>b.x&&
            y<b.Bottom()&&Bottom()>b.y;
    }
};

inline bool ValidViewport(double width,double height) noexcept {
    return Finite(width)&&Finite(height)&&width>=360.0&&height>=320.0&&
        width<=16384.0&&height<=16384.0;
}

struct ScreenPoint final {
    double x=0.0;
    double y=0.0;
    bool valid=false;
};

struct MapBounds final {
    double minimumX=-4200.0;
    double maximumX=4200.0;
    double minimumY=-3000.0;
    double maximumY=3000.0;
    bool Valid() const noexcept {
        return Finite(minimumX)&&Finite(maximumX)&&
            Finite(minimumY)&&Finite(maximumY)&&
            maximumX>minimumX+1.0&&maximumY>minimumY+1.0&&
            minimumX>=-MaximumPositionCm&&maximumX<=MaximumPositionCm&&
            minimumY>=-MaximumPositionCm&&maximumY<=MaximumPositionCm;
    }
};

inline ScreenPoint ProjectScreen(Point world,Rect view,
    MapBounds bounds={}) noexcept {
    if(!view.Valid()||!bounds.Valid()||!Finite(world)||
       world.x<bounds.minimumX||world.x>bounds.maximumX ||
       world.y<bounds.minimumY||world.y>bounds.maximumY)
        return {};
    const double u=(world.x-bounds.minimumX)/
        (bounds.maximumX-bounds.minimumX);
    const double v=(world.y-bounds.minimumY)/
        (bounds.maximumY-bounds.minimumY);
    return {view.x+u*view.width,
            view.y+(1.0-v)*view.height,true};
}

inline std::optional<Point> UnprojectScreen(double x,double y,
    Rect view,MapBounds bounds={}) noexcept {
    if(!view.Contains(x,y)||!bounds.Valid())return std::nullopt;
    const double u=(x-view.x)/view.width;
    const double v=1.0-(y-view.y)/view.height;
    return Point{bounds.minimumX+u*(bounds.maximumX-bounds.minimumX),
                 bounds.minimumY+v*(bounds.maximumY-bounds.minimumY),0.0};
}

inline bool ClipLineToRect(double& x1,double& y1,double& x2,double& y2,
    Rect rect) noexcept {
    if(!rect.Valid()||!Finite(x1)||!Finite(y1)||!Finite(x2)||!Finite(y2))
        return false;
    const double dx=x2-x1,dy=y2-y1;
    double enter=0.0,exit=1.0;
    const std::array<double,4> p{-dx,dx,-dy,dy};
    const std::array<double,4> q{x1-rect.x,rect.Right()-x1,
                                 y1-rect.y,rect.Bottom()-y1};
    for(std::size_t i=0;i<4;++i) {
        if(std::abs(p[i])<1e-12) {
            if(q[i]<0.0)return false;
        } else {
            const double fraction=q[i]/p[i];
            if(p[i]<0.0)enter=std::max(enter,fraction);
            else exit=std::min(exit,fraction);
            if(enter>exit)return false;
        }
    }
    const double startX=x1,startY=y1;
    x1=startX+enter*dx;
    y1=startY+enter*dy;
    x2=startX+exit*dx;
    y2=startY+exit*dy;
    return Finite(x1)&&Finite(y1)&&Finite(x2)&&Finite(y2);
}

inline constexpr std::size_t MaximumVisibleClipCards=8;

enum class PanelAction : std::uint8_t {
    None, PlayPause, Backward, Forward, Focus,
    ZoomIn, ZoomOut, BrowseClips, HidePanel, Seek,
    SelectClip, SelectActor
};

struct PanelControl final {
    Rect bounds{};
    PanelAction action=PanelAction::None;
    int index=-1;
    bool enabled=false;
};

struct ReplayPanelLayout final {
    bool valid=false;
    bool touch=false;
    bool compact=false;
    Rect viewport{};
    Rect panel{};
    Rect title{};
    Rect map{};
    Rect scrub{};
    Rect status{};
    Rect events{};
    std::array<PanelControl,8> controls{};
    std::array<PanelControl,MaximumVisibleClipCards> clipCards{};
    std::size_t visibleClips=0;
    double scale=1.0;
    bool overlapsReserved=false;
};

inline bool PanelInside(const ReplayPanelLayout& layout) noexcept {
    if(!layout.valid || !layout.panel.Valid() ||
       !layout.panel.Within(layout.viewport)||
       !layout.title.Within(layout.panel)||
       !layout.map.Within(layout.panel)||
       !layout.scrub.Within(layout.panel)||
       !layout.status.Within(layout.panel)||
       !layout.events.Within(layout.panel))return false;
    for(const auto& control:layout.controls)
        if(control.enabled && !control.bounds.Within(layout.panel))return false;
    for(std::size_t i=0;i<layout.visibleClips;++i)
        if(!layout.clipCards[i].bounds.Within(layout.panel))return false;
    return !layout.overlapsReserved;
}

inline ReplayPanelLayout CalculatePanel(double screenWidth,double screenHeight,
    bool touch,bool visible,bool resultsOpen,Rect reserved={},
    std::size_t clipCount=0) noexcept {
    ReplayPanelLayout layout;
    if(!visible||!resultsOpen||!ValidViewport(screenWidth,screenHeight) ||
       clipCount>MaximumClips)return layout;
    layout.viewport={0,0,screenWidth,screenHeight};
    layout.touch=touch;
    layout.compact=touch||screenWidth<1100||screenHeight<700;
    layout.scale=std::clamp(std::min(screenWidth/1366.0,screenHeight/768.0),
        0.75,1.5);
    const double margin=10.0*layout.scale;
    const double desiredWidth=layout.compact?
        std::min(screenWidth-2*margin,480.0*layout.scale):
        std::min(screenWidth*0.46,660.0*layout.scale);
    const double width=std::max(340.0,desiredWidth);
    const double panelHeight=layout.compact?
        std::min(screenHeight-2*margin,480.0*layout.scale):
        std::min(screenHeight-2*margin,580.0*layout.scale);
    const double x=layout.compact?margin:screenWidth-width-margin;
    const double y=margin;
    layout.panel={x,y,width,panelHeight};
    if(reserved.Valid()&&layout.panel.Overlaps(reserved)) {
        const double alternate=reserved.Right()+margin;
        if(alternate+width<=screenWidth-margin)layout.panel.x=alternate;
        else if(reserved.x-width-margin>=margin)
            layout.panel.x=reserved.x-width-margin;
        else {
            layout.overlapsReserved=true;
            return {};
        }
    }
    const double pad=12.0*layout.scale;
    const double inner=width-2*pad;
    const double titleHeight=26.0*layout.scale;
    layout.title={layout.panel.x+pad,layout.panel.y+pad,inner,titleHeight};
    double cursor=layout.title.Bottom()+7.0*layout.scale;
    const double mapHeight=layout.compact?
        std::max(90.0,180.0*layout.scale):
        std::max(130.0,270.0*layout.scale);
    layout.map={layout.panel.x+pad,cursor,inner,mapHeight};
    cursor=layout.map.Bottom()+8.0*layout.scale;
    layout.scrub={layout.panel.x+pad,cursor,inner,12.0*layout.scale};
    cursor=layout.scrub.Bottom()+10.0*layout.scale;
    layout.status={layout.panel.x+pad,cursor,inner,22.0*layout.scale};
    cursor=layout.status.Bottom()+8.0*layout.scale;
    const double buttonHeight=touch?36.0*layout.scale:29.0*layout.scale;
    const double gap=4.0*layout.scale;
    const double cellWidth=(inner-gap*7)/8.0;
    const std::array<PanelAction,8> actions{
        PanelAction::PlayPause,PanelAction::Backward,
        PanelAction::Forward,PanelAction::Focus,
        PanelAction::ZoomIn,PanelAction::ZoomOut,
        PanelAction::BrowseClips,PanelAction::HidePanel};
    for(std::size_t i=0;i<layout.controls.size();++i) {
        layout.controls[i]={{layout.panel.x+pad+i*(cellWidth+gap),cursor,
            cellWidth,buttonHeight},actions[i],-1,true};
    }
    cursor+=buttonHeight+7.0*layout.scale;
    layout.events={layout.panel.x+pad,cursor,inner,
        std::min(layout.panel.Bottom()-pad-cursor,68.0*layout.scale)};
    if(layout.events.height<12.0*layout.scale)return {};
    layout.visibleClips=std::min(clipCount,MaximumVisibleClipCards);
    if(layout.visibleClips>0) {
        // Every clip card is horizontal and contained in the event strip.
        const double clipGap=3.0*layout.scale;
        const double clipWidth=(inner-clipGap*(layout.visibleClips-1))/layout.visibleClips;
        for(std::size_t i=0;i<layout.visibleClips;++i) {
            layout.clipCards[i]={{layout.events.x+i*(clipWidth+clipGap),
                layout.events.y,clipWidth,layout.events.height},
                PanelAction::SelectClip,static_cast<int>(i),true};
        }
    }
    layout.valid=true;
    if(!PanelInside(layout))return {};
    for(std::size_t i=0;i<layout.controls.size();++i)
        for(std::size_t j=i+1;j<layout.controls.size();++j)
            if(layout.controls[i].bounds.Overlaps(layout.controls[j].bounds))
                return {};
    return layout;
}

struct PanelHit final {
    bool consumed=false;
    PanelAction action=PanelAction::None;
    int index=-1;
    double fraction=0.0;
};

inline PanelHit HitPanel(const ReplayPanelLayout& panel,
    double px,double py) noexcept {
    PanelHit result;
    if(!panel.valid||!Finite(px)||!Finite(py)||!panel.panel.Contains(px,py))
        return result;
    result.consumed=true;
    for(const auto& control:panel.controls) {
        if(control.enabled&&control.bounds.Contains(px,py)) {
            result.action=control.action;
            result.index=control.index;
            return result;
        }
    }
    for(std::size_t i=0;i<panel.visibleClips;++i) {
        if(panel.clipCards[i].bounds.Contains(px,py)) {
            result.action=PanelAction::SelectClip;
            result.index=static_cast<int>(i);
            return result;
        }
    }
    if(panel.scrub.Contains(px,py)) {
        result.action=PanelAction::Seek;
        result.fraction=Clamp01((px-panel.scrub.x)/panel.scrub.width);
    }
    return result;
}

} // namespace latebrake::studio
