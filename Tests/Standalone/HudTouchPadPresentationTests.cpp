#include "UI/HudTouchPadPresentation.h"

#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>

namespace
{
void Check(bool condition, const char* reason)
{
    if (!condition) { std::cerr << reason << '\n'; std::exit(EXIT_FAILURE); }
}
bool Same(latebrake::HudTimingRect a, latebrake::HudTimingRect b)
{
    return a.X==b.X && a.Y==b.Y && a.Width==b.Width && a.Height==b.Height;
}
}
int main()
{
    using namespace latebrake;
    // Representative real HUD proportions: steering, pedals, and the
    // smallest middle-column action rectangle. Actual input hit testing
    // is intentionally not part of this presentation policy.
    for (const auto& viewport : std::array<std::array<double,2>,8>{{
        {240,240},{360,640},{640,360},{800,480},{1280,720},
        {1920,1080},{1080,1920},{3440,1440}}})
    {
        const double w=viewport[0],h=viewport[1];
        for (const auto& hit : std::array<HudTimingRect,4>{{
            {w*.04,h*.62,w*.42,h*.32},{w*.59,h*.52,w*.37,h*.19},
            {w*.69,h*.04,w*.27,h*.10},{w*.43,h*.28,w*.23,h*.10}}})
        {
            const auto idle=CalculateHudTouchPadPresentation(w,h,hit,false);
            const auto held=CalculateHudTouchPadPresentation(w,h,hit,true);
            Check(idle.Valid && held.Valid && !idle.Pressed && held.Pressed,
                "explicit held state drives presentation only");
            Check(Same(idle.Background,hit) && Same(held.Background,hit),
                "background exactly matches input region");
            Check(Same(idle.CaptionBounds,held.CaptionBounds) &&
                Same(idle.PressRail,held.PressRail),"stable geometry across press");
            Check(ContainsHudTimingRect(hit,idle.CaptionBounds) &&
                ContainsHudTimingRect(hit,idle.PressRail) &&
                idle.CaptionBounds.Y+idle.CaptionBounds.Height<idle.PressRail.Y,
                "caption cannot cross reserved indicator rail");
            const auto text=FitHudTouchPadCaption(idle,.9,true,
                [](bool compact,double scale){return HudTimingExtent{
                    (compact?24.0:48.0)*scale,12.0*scale};});
            Check(text.Valid && text.Placement.Scale>=.6,
                "measured full or explicit compact label fits supported phone");
        }
    }
    const auto small=CalculateHudTouchPadPresentation(240,240,{103.2,67.2,55.2,24},false);
    int probes=0;
    const auto fallback=FitHudTouchPadCaption(small,.9,true,
        [&](bool compact,double scale){++probes;return HudTimingExtent{
            (compact?20.0:200.0)*scale,10.0*scale};});
    Check(fallback.Valid && fallback.Compact && probes<=6,"bounded equivalent short label");
    Check(!FitHudTouchPadCaption(small,.9,false,
        [](bool,double){return HudTimingExtent{200,10};}).Valid,
        "no clipping when complete action cannot fit");
    const double nan=std::numeric_limits<double>::quiet_NaN();
    const double inf=std::numeric_limits<double>::infinity();
    for (double bad : {nan,inf,-1.0,0.0})
        Check(!FitHudTouchPadCaption(small,.9,true,[&](bool,double){
            return HudTimingExtent{bad,10};}).Valid,"reject invalid glyph measurement");
    for (const auto& rect : std::array<HudTimingRect,8>{{
        {-1,0,20,20},{0,-1,20,20},{0,0,0,20},{0,0,20,11},
        {230,0,20,20},{0,230,20,20},{0,0,nan,20},{0,0,20,inf}}})
        Check(!CalculateHudTouchPadPresentation(240,240,rect,true).Valid,"invalid pad rejected");
    auto invalid=small;
    invalid.CaptionBounds=invalid.PressRail;
    Check(!FitHudTouchPadCaption(invalid,.9,true,[](bool,double){
        return HudTimingExtent{1,1};}).Valid,"forged overlapping geometry rejected");
    std::mt19937 rng(20261202);
    for (int i=0;i<30000;++i)
    {
        const double w=240+rng()%3000,h=240+rng()%3000;
        const double bw=12+rng()%static_cast<unsigned>(w-12);
        const double bh=12+rng()%static_cast<unsigned>(h-12);
        const double x=(w-bw)*(rng()%100)/100.0;
        const double y=(h-bh)*(rng()%100)/100.0;
        const HudTimingRect hit{x,y,bw,bh};
        const auto p=CalculateHudTouchPadPresentation(w,h,hit,(i%2)!=0);
        Check(p.Valid && Same(p.Background,hit) && p.Pressed==((i%2)!=0),
            "random in-viewport pad preserves original geometry");
        Check(ContainsHudTimingRect(hit,p.CaptionBounds) &&
            ContainsHudTimingRect(hit,p.PressRail),"random caption and indicator contained");
    }
    std::cout << "HudTouchPadPresentation: 30000 random pads and all edge cases passed\n";
}
