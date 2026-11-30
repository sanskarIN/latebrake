#pragma once
#include "ReplayStudio/ReplayStudioDashboard.h"
#include "ReplayStudio/ReplayStudioGeometry.h"
#include "ReplayStudio/ReplayStudioTrails.h"
#include "ReplayStudio/ReplayStudioTelemetry.h"
#include "ReplayStudio/ReplayStudioStoryboard.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::studio {

// Semantic draw plan used by a future Unreal Canvas/UMG adapter. This
// portable planner issues no GPU, canvas, physics or input commands itself.
inline constexpr std::size_t MaximumDrawPrimitives=1024;

enum class DrawPrimitiveKind : std::uint8_t {
    FilledRect, StrokeRect, Line, Label, CarMarker,
    FocusRing, ChartGridLine, ScrubCursor, EventTick
};
enum class DrawSemanticColor : std::uint8_t {
    Surface, Raised, PrimaryText, SecondaryText, Accent, Warning,
    Muted, Selected, Track, Rival, MapTrail, Focus, Chart, Good, Poor
};
enum class DrawTextToken : std::uint8_t {
    None, ReplayStudio, SourceOnly, NoRaceAuthority, Map,
    Timeline, Paused, Playing, FrameCount, Speed, Brake,
    EvidenceQuality, EventCount, CurrentClip, FocusCar, NoData,
    TimeSeconds, ChartLabel, KeyboardHelp, OfficialResultsSeparate,
    FullscreenExit, LowEvidence
};
struct DrawPrimitive final {
    bool valid=false;
    DrawPrimitiveKind kind=DrawPrimitiveKind::FilledRect;
    DrawSemanticColor ink=DrawSemanticColor::Surface;
    Rect bounds{};
    ScreenPoint begin{};
    ScreenPoint end{};
    DrawTextToken text=DrawTextToken::None;
    double numeric=0.0;
    int slot=-1;
    bool selected=false;
    bool clipToViewport=true;
    bool changesGame=false;
};
struct RenderPlan final {
    RenderPlan():operations(MaximumDrawPrimitives){}
    bool valid=false;
    bool sourceOnly=true;
    bool mutatesCanvas=false;
    bool mutatesScene=false;
    bool hasPhysicsAuthority=false;
    Rect viewport{};
    std::uint64_t attempt=0;
    double cursor=0.0;
    int focus=0;
    std::size_t count=0;
    std::size_t discarded=0;
    std::vector<DrawPrimitive> operations;
    const DrawPrimitive* At(std::size_t i) const noexcept {
        return i<count?&operations[i]:nullptr;
    }
};

inline bool DrawItemInside(const DrawPrimitive& primitive,
    Rect viewport) noexcept {
    if(!primitive.valid||primitive.changesGame||!viewport.Valid()||
       !Finite(primitive.numeric))return false;
    if(primitive.kind==DrawPrimitiveKind::Line ||
       primitive.kind==DrawPrimitiveKind::ChartGridLine)
        return primitive.begin.valid&&primitive.end.valid&&
            viewport.Contains(primitive.begin.x,primitive.begin.y)&&
            viewport.Contains(primitive.end.x,primitive.end.y);
    return primitive.bounds.Valid()&&primitive.bounds.Within(viewport);
}

class RenderPlanBuilder final {
public:
    void Reset(Rect viewport) noexcept {
        state_={};
        state_.viewport=viewport;
        state_.valid=viewport.Valid();
    }
    bool Insert(DrawPrimitive shape) noexcept {
        if(!state_.valid||!DrawItemInside(shape,state_.viewport)||
           state_.count>=MaximumDrawPrimitives) {
            ++state_.discarded;
            return false;
        }
        state_.operations[state_.count++]=shape;
        return true;
    }
    bool Fill(Rect bounds,DrawSemanticColor color) noexcept {
        DrawPrimitive item;
        item.valid=true;item.bounds=bounds;
        item.kind=DrawPrimitiveKind::FilledRect;
        item.ink=color;
        return Insert(item);
    }
    bool Outline(Rect bounds,DrawSemanticColor color,bool selected=false) noexcept {
        DrawPrimitive item;
        item.valid=true;item.bounds=bounds;
        item.kind=selected?DrawPrimitiveKind::FocusRing:
            DrawPrimitiveKind::StrokeRect;
        item.ink=color;
        item.selected=selected;
        return Insert(item);
    }
    bool Label(Rect bounds,DrawTextToken token,DrawSemanticColor ink,
        double value=0.0) noexcept {
        if(token==DrawTextToken::None)return false;
        DrawPrimitive item;
        item.valid=true;item.bounds=bounds;
        item.kind=DrawPrimitiveKind::Label;
        item.ink=ink;item.text=token;item.numeric=value;
        return Insert(item);
    }
    bool Line(ScreenPoint a,ScreenPoint b,DrawSemanticColor ink,
        DrawPrimitiveKind kind=DrawPrimitiveKind::Line) noexcept {
        if(!a.valid||!b.valid)return false;
        DrawPrimitive item;
        item.valid=true;item.kind=kind;
        item.begin=a;item.end=b;item.ink=ink;
        return Insert(item);
    }
    bool Cursor(Rect bounds,double cursor) noexcept {
        DrawPrimitive item;
        item.valid=true;item.bounds=bounds;
        item.kind=DrawPrimitiveKind::ScrubCursor;
        item.ink=DrawSemanticColor::Accent;
        item.numeric=cursor;
        return Insert(item);
    }
    RenderPlan Take() const noexcept {return state_;}
private:
    RenderPlan state_{};
};

inline RenderPlan RenderReplayMap(const Timeline& timeline,
    const Observation& sample,Rect viewport,Rect map,int focus,
    double trailSeconds=2.0,bool drawTrails=true) noexcept {
    RenderPlan out;
    if(!timeline.HasPlayback()||!ValidObservation(sample)||
       !viewport.Valid()||!map.Valid()||!map.Within(viewport)||
       !ValidSlot(focus)||!Finite(trailSeconds)||trailSeconds<0.1||
       trailSeconds>10.0)return out;
    RenderPlanBuilder plan;
    plan.Reset(viewport);
    plan.Fill(map,DrawSemanticColor::Surface);
    if(drawTrails) {
        TimeRange visible{std::max(timeline.First()->activeSeconds,
            sample.seconds-trailSeconds),sample.seconds};
        if(visible.Valid())for(int car=0;car<static_cast<int>(CarCount);++car) {
            auto trail=BuildReplayTrail(timeline,car,map,visible,true,112);
            if(!trail.valid)continue;
            for(std::size_t segment=0;segment<trail.segmentCount;++segment) {
                const auto& row=trail.segments[segment];
                plan.Line(row.begin,row.end,car==focus?
                    DrawSemanticColor::Focus:DrawSemanticColor::MapTrail);
            }
        }
    }
    auto markers=BuildReplayMapMarkers(sample,map,focus);
    if(!markers.valid)return out;
    for(const auto& marker:markers.cars) {
        if(!marker.valid||marker.selected)continue;
        const double radius=4.0;
        Rect square{marker.center.x-radius,marker.center.y-radius,
            2*radius,2*radius};
        if(!square.Within(map))continue;
        DrawPrimitive item;
        item.valid=true;item.bounds=square;
        item.kind=DrawPrimitiveKind::CarMarker;
        item.ink=DrawSemanticColor::Rival;
        item.slot=marker.slot;
        plan.Insert(item);
        if(marker.nose.valid)
            plan.Line(marker.center,marker.nose,DrawSemanticColor::Rival);
    }
    const auto& selected=markers.cars[static_cast<std::size_t>(focus)];
    if(selected.valid) {
        const double radius=6.0;
        Rect square{selected.center.x-radius,selected.center.y-radius,
            2*radius,2*radius};
        if(square.Within(map)) {
            DrawPrimitive item;
            item.valid=true;item.bounds=square;
            item.kind=DrawPrimitiveKind::CarMarker;
            item.selected=true;
            item.ink=DrawSemanticColor::Selected;
            item.slot=focus;
            plan.Insert(item);
            plan.Outline(square,DrawSemanticColor::Focus,true);
        }
    }
    out=plan.Take();
    out.attempt=sample.attempt;
    out.cursor=sample.seconds;
    out.focus=focus;
    out.valid=out.valid&&out.count>0;
    return out;
}

inline RenderPlan RenderTelemetryChart(const TelemetrySeries& series,
    Rect viewport,Rect chart,double cursor) noexcept {
    RenderPlan out;
    if(!series.valid||!viewport.Valid()||!chart.Valid()||
       !chart.Within(viewport)||!Finite(cursor)||
       cursor<series.firstSeconds||cursor>series.lastSeconds)return out;
    const auto axis=ChooseAxis(series.minimum,series.maximum);
    if(!axis.valid)return out;
    RenderPlanBuilder plan;
    plan.Reset(viewport);
    plan.Fill(chart,DrawSemanticColor::Surface);
    for(unsigned tick=0;tick<axis.ticks;++tick) {
        const double value=axis.minimum+tick*axis.tickStep;
        const double fraction=(value-axis.minimum)/
            (axis.maximum-axis.minimum);
        const double y=std::clamp(chart.Bottom()-fraction*chart.height,
            chart.y,chart.Bottom());
        plan.Line({chart.x,y,true},{chart.Right(),y,true},
            DrawSemanticColor::Muted,DrawPrimitiveKind::ChartGridLine);
    }
    const auto point=[&](const TelemetryPlotPoint& source)->ScreenPoint {
        if(!source.valid)return {};
        const double u=(source.seconds-series.firstSeconds)/
            (series.lastSeconds-series.firstSeconds);
        const double v=(source.value-axis.minimum)/
            (axis.maximum-axis.minimum);
        if(!Finite(u)||!Finite(v))return {};
        return {chart.x+Clamp01(u)*chart.width,
                chart.Bottom()-Clamp01(v)*chart.height,true};
    };
    for(std::size_t i=1;i<series.count;++i) {
        auto a=point(series.points[i-1]);
        auto b=point(series.points[i]);
        plan.Line(a,b,DrawSemanticColor::Chart);
    }
    const double fraction=(cursor-series.firstSeconds)/
        (series.lastSeconds-series.firstSeconds);
    const double x=chart.x+Clamp01(fraction)*chart.width;
    plan.Line({x,chart.y,true},{x,chart.Bottom(),true},
        DrawSemanticColor::Accent,DrawPrimitiveKind::ChartGridLine);
    out=plan.Take();
    out.focus=series.focusSlot;
    out.cursor=cursor;
    out.valid=out.valid&&out.count>0;
    return out;
}

inline RenderPlan RenderStoryboardStrip(const StoryboardPage& storyboard,
    Rect viewport) noexcept {
    RenderPlan out;
    if(!storyboard.valid||!viewport.Valid())return out;
    RenderPlanBuilder plan;
    plan.Reset(viewport);
    for(std::size_t i=0;i<storyboard.visibleCount;++i) {
        const auto& card=storyboard.cards[i];
        if(!card.valid || !card.bounds.Valid() ||
           !card.bounds.Within(viewport))continue;
        plan.Fill(card.bounds,card.selected?
            DrawSemanticColor::Selected:DrawSemanticColor::Raised);
        plan.Outline(card.bounds,card.selected?
            DrawSemanticColor::Focus:DrawSemanticColor::Muted,card.selected);
        Rect text{card.bounds.x+4.0,card.bounds.y+4.0,
            std::max(1.0,card.bounds.width-8.0),
            std::min(16.0,std::max(1.0,card.bounds.height-8.0))};
        if(text.Within(card.bounds))
            plan.Label(text,DrawTextToken::CurrentClip,DrawSemanticColor::PrimaryText,
                static_cast<double>(card.clipId));
    }
    out=plan.Take();
    out.valid=out.valid && out.count>0;
    return out;
}

} // namespace latebrake::studio
