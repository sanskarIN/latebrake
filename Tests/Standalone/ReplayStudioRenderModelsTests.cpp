#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioRenderModels.h"
#include <cassert>
#include <cmath>
#include <limits>
using namespace latebrake::studio;
int main() {
    auto timeline=fixture::MakeTimeline(150);
    Rect viewport{0,0,1440,900};
    Rect map{30,30,780,560};
    const auto observed=timeline.Evaluate(3.0);
    auto render=RenderReplayMap(timeline,observed,viewport,map,0);
    assert(render.valid&&render.count>0);
    assert(render.attempt==17&&!render.hasPhysicsAuthority);
    assert(!render.mutatesScene);
    for(std::size_t i=0;i<render.count;++i)
        assert(DrawItemInside(*render.At(i),viewport));
    auto invalid=RenderReplayMap(timeline,{},viewport,map,0);
    assert(!invalid.valid);
    assert(!RenderReplayMap(timeline,observed,viewport,{0,0,6000,6000},0).valid);
    assert(!RenderReplayMap(timeline,observed,viewport,map,6).valid);
    auto series=BuildTelemetrySeries(timeline,0,TelemetryChannel::SpeedKmh);
    assert(series.valid);
    auto chart=RenderTelemetryChart(series,viewport,{40,40,700,300},3.0);
    assert(chart.valid&&chart.count>1);
    assert(!chart.hasPhysicsAuthority);
    for(std::size_t i=0;i<chart.count;++i)
        assert(DrawItemInside(*chart.At(i),viewport));
    assert(!RenderTelemetryChart(series,viewport,{40,40,700,300},-1).valid);
    assert(!RenderTelemetryChart({},viewport,{40,40,700,300},3.0).valid);
    ClipEditor editor;
    assert(editor.Bind(timeline));
    assert(editor.Insert(timeline,0,1,30,0,"Start sequence").accepted);
    assert(editor.Insert(timeline,1,30,70,2,"Close traffic").accepted);
    auto storyboard=BuildStoryboard(editor.Read(),timeline,{20,620,900,120},0,1);
    assert(storyboard.valid);
    auto strip=RenderStoryboardStrip(storyboard,viewport);
    assert(strip.valid&&strip.count>=4);
    for(std::size_t i=0;i<strip.count;++i)
        assert(DrawItemInside(*strip.At(i),viewport));
    RenderPlanBuilder builder;
    builder.Reset(viewport);
    assert(builder.Fill({1,1,10,10},DrawSemanticColor::Surface));
    assert(!builder.Fill({-10,0,10,10},DrawSemanticColor::Surface));
    assert(!builder.Label({0,0,20,20},DrawTextToken::None,
        DrawSemanticColor::PrimaryText));
    for(std::size_t i=0;i<MaximumDrawPrimitives-1;++i)
        assert(builder.Fill({1,1,10,10},DrawSemanticColor::Muted));
    assert(!builder.Fill({1,1,10,10},DrawSemanticColor::Muted));
    auto budget=builder.Take();
    assert(budget.count==MaximumDrawPrimitives);
    assert(budget.discarded==2);
    assert(!builder.Line({0,0,false},{1,1,true},DrawSemanticColor::Focus));
    return 0;
}
