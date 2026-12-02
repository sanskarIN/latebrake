#include "UI/HudTimingRibbon.h"

#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>

namespace
{
void Check(bool condition, const char* message)
{
    if (!condition) { std::cerr << message << '\n'; std::exit(EXIT_FAILURE); }
}
}

int main()
{
    using namespace latebrake;
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    const auto minute = ReadHudTimingClock(59.999);
    Check(minute.Valid && minute.Minutes == 1 && minute.Seconds == 0 &&
        minute.Hundredths == 0, "clock carries into next minute");
    const auto before = ReadHudTimingClock(59.994);
    Check(before.Valid && before.Minutes == 0 && before.Seconds == 59 &&
        before.Hundredths == 99, "last hundredth of minute");
    for (double bad : {nan, inf, -inf, -0.01, HudTimingMaxSeconds + 1.0})
        Check(!ReadHudTimingClock(bad).Valid, "invalid time is not zero time");
    for (int ticks = 0; ticks < 600000; ++ticks)
    {
        const auto clock = ReadHudTimingClock(ticks / 100.0);
        Check(clock.Valid && clock.Seconds >= 0 && clock.Seconds < 60 &&
            clock.Hundredths >= 0 && clock.Hundredths < 100 &&
            clock.Minutes * 6000 + clock.Seconds * 100 + clock.Hundredths == ticks,
            "integer hundredth round trip");
    }
    const auto max = ReadHudTimingClock(HudTimingMaxSeconds);
    Check(max.Valid && max.Minutes * 60.0 + max.Seconds == HudTimingMaxSeconds,
        "upper clock bound");
    for (int laps = 1; laps <= 12; ++laps)
        for (int gates = 1; gates <= 64; ++gates)
            for (int credit = 0; credit <= laps * gates; ++credit)
            {
                const bool finished = credit == laps * gates;
                const auto p = ReadHudTimingProgress(credit / gates, laps,
                    credit % gates, gates, finished);
                Check(p.Valid && p.Laps == laps && p.Gates == gates &&
                    p.Finished == finished && p.Lap == std::min(credit / gates + 1, laps) &&
                    p.NextGate == (finished ? 0 : credit % gates + 1),
                    "valid gate and lap snapshot");
            }
    for (auto p : {ReadHudTimingProgress(-1,3,0,4,false),
        ReadHudTimingProgress(3,3,0,4,false), ReadHudTimingProgress(1,3,4,4,false),
        ReadHudTimingProgress(0,3,0,4,true), ReadHudTimingProgress(3,3,1,4,true),
        ReadHudTimingProgress(0,0,0,4,false), ReadHudTimingProgress(0,3,0,0,false),
        ReadHudTimingProgress(0,3,0,257,false),
        ReadHudTimingProgress(0,std::numeric_limits<int>::max(),0,4,false)})
        Check(!p.Valid, "inconsistent progress rejected");
    const auto plan = CalculateHudTimingRibbon(1280,720,24,120,640,26,1,12,640,
        false,false,true);
    Check(plan.Valid && plan.ReservedRows == 2 && plan.NextY == 172,
        "desktop replaces exactly two rows");
    for (std::size_t i = 0; i < plan.Tiles.size(); ++i)
    {
        const auto& t = plan.Tiles[i];
        Check(ContainsHudTimingRect(plan.Lane,t.Background) &&
            ContainsHudTimingRect(t.Background,t.Label) &&
            ContainsHudTimingRect(t.Background,t.Value), "tile contained");
        if (i > 0) Check(t.Background.X > plan.Tiles[i-1].Background.X +
            plan.Tiles[i-1].Background.Width, "distinct tiles");
    }
    for (const auto& p : {
        CalculateHudTimingRibbon(640,360,10,40,300,20,0.6,5,300,true,false,true),
        CalculateHudTimingRibbon(1280,720,24,120,640,26,1,12,640,false,true,true),
        CalculateHudTimingRibbon(1280,720,24,120,640,26,1,12,640,false,false,false),
        CalculateHudTimingRibbon(1280,720,24,120,640,26,1,1,640,false,false,true),
        CalculateHudTimingRibbon(1280,720,24,120,640,26,1,81,640,false,false,true),
        CalculateHudTimingRibbon(1280,720,24,120,640,26,1,12,170,false,false,true),
        CalculateHudTimingRibbon(1280,720,24,120,nan,26,1,12,640,false,false,true),
        CalculateHudTimingRibbon(1280,720,24,120,640,inf,1,12,640,false,false,true),
        CalculateHudTimingRibbon(1280,720,-1,120,640,26,1,12,640,false,false,true),
        CalculateHudTimingRibbon(1280,720,24,120,200,26,1,12,640,false,false,true),
        CalculateHudTimingRibbon(1280,720,1000,120,640,26,1,12,640,false,false,true)})
        Check(!p.Valid, "unsafe layout falls back");
    const auto fit = MeasureHudTimingRibbon(plan,1.0,
        [](std::size_t i, bool value,double s) {
            return HudTimingExtent{(value ? 42.0 + 10.0*i : 35.0)*s, 12.0*s};
        });
    Check(fit.Valid, "all six real measurements fit");
    for (std::size_t i=0; i<3; ++i)
    {
        Check(fit.Labels[i].Valid && fit.Values[i].Valid, "both label and value placed");
        Check(fit.Labels[i].Scale >= 0.6 && fit.Values[i].Scale >= 0.6,
            "minimum readable scale");
    }
    int probes = 0;
    const auto failed = MeasureHudTimingRibbon(plan,1.0,
        [&](std::size_t i,bool value,double s) {
            ++probes;
            return HudTimingExtent{i == 2 && value ? 10000.0 : 40.0*s,12.0*s};
        });
    Check(!failed.Valid && probes <= 18, "one oversized value forces bounded fallback");
    for (double bad : {nan, inf, -1.0, 0.0})
        Check(!MeasureHudTimingRibbon(plan,1.0,[&](std::size_t,bool,double){
            return HudTimingExtent{bad,10}; }).Valid,"bad font measurement fails closed");
    auto corrupted = plan;
    corrupted.Tiles[1].Value.Y = -5;
    Check(!MeasureHudTimingRibbon(corrupted,1.0,[](std::size_t,bool,double){
        return HudTimingExtent{10,10}; }).Valid, "corrupt external plan fails closed");
    corrupted = plan;
    corrupted.Tiles[1] = corrupted.Tiles[0];
    Check(!MeasureHudTimingRibbon(corrupted,1.0,[](std::size_t,bool,double){
        return HudTimingExtent{10,10}; }).Valid, "overlapping tile rejected");
    std::mt19937 random(20261202);
    int admitted = 0;
    for (int i=0; i<20000; ++i)
    {
        const double w = 900 + random()%4000;
        const double h = 600 + random()%1800;
        const double s = 0.6 + (random()%61)/100.0;
        const double step = 26*s;
        const double y = 20 + random()%static_cast<unsigned>(h);
        const double safe = w*(0.2+(random()%60)/100.0);
        const double warning = h-60;
        const auto p = CalculateHudTimingRibbon(w,h,20,y,safe,step,s,20,warning,
            false,false,true);
        if (!p.Valid) continue;
        ++admitted;
        Check(p.ReservedRows==2 && p.NextY<=warning &&
            ContainsHudTimingRect({0,0,w,h},p.Lane) && p.Lane.Width<=safe,
            "random viewport preserves reserved status and text lane");
        for (const auto& tile : p.Tiles)
            Check(ContainsHudTimingRect(p.Lane,tile.Background), "random tile stays in lane");
    }
    Check(admitted>5000,"randomized test exercises substantial valid coverage");
    std::cout << "HudTimingRibbon passed: 600000 clock values, 20000 layouts ("
              << admitted << " admitted), all progress and fitting cases.\n";
}
