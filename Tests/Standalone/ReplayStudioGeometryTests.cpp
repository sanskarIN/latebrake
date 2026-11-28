#include "ReplayStudio/ReplayStudioGeometry.h"
#include <cassert>
#include <limits>
using namespace latebrake::studio;
int main() {
    assert(!CalculatePanel(0,1080,false,true,true).valid);
    assert(!CalculatePanel(1920,1080,false,false,true).valid);
    assert(!CalculatePanel(1920,1080,false,true,false).valid);
    for(const auto& [w,h]:{std::pair{1920.0,1080.0},
                          std::pair{1280.0,720.0},
                          std::pair{1366.0,768.0},
                          std::pair{1080.0,820.0},
                          std::pair{800.0,600.0},
                          std::pair{400.0,600.0}}) {
        for(bool touch:{false,true}) {
            auto panel=CalculatePanel(w,h,touch,true,true,{},5);
            assert(panel.valid);
            assert(PanelInside(panel));
            assert(panel.visibleClips==5);
            const auto hit=HitPanel(panel,
                panel.scrub.x+panel.scrub.width/2,panel.scrub.y+2);
            assert(hit.consumed);
            assert(hit.action==PanelAction::Seek);
            assert(std::abs(hit.fraction-0.5)<1e-7);
            for(const auto& button:panel.controls) {
                const auto selected=HitPanel(panel,button.bounds.x+2,button.bounds.y+2);
                assert(selected.consumed);
                assert(selected.action==button.action);
            }
            assert(!HitPanel(panel,-1,-1).consumed);
        }
    }
    const Rect map{100,50,400,300};
    auto origin=ProjectScreen({-4200,-3000,0},map);
    auto corner=ProjectScreen({4200,3000,0},map);
    assert(origin.valid&&corner.valid);
    assert(std::abs(origin.x-100.0)<1e-8);
    assert(std::abs(origin.y-350.0)<1e-8);
    assert(std::abs(corner.x-500.0)<1e-8);
    assert(std::abs(corner.y-50.0)<1e-8);
    assert(!ProjectScreen({9000,0,0},map).valid);
    const auto world=UnprojectScreen(300,200,map);
    assert(world&&std::abs(world->x)<1e-7&&std::abs(world->y)<1e-7);
    assert(!UnprojectScreen(0,0,map));
    double x1=0,y1=200,x2=700,y2=200;
    assert(ClipLineToRect(x1,y1,x2,y2,map));
    assert(std::abs(x1-100.0)<1e-8);
    assert(std::abs(x2-500.0)<1e-8);
    x1=0;y1=0;x2=20;y2=20;
    assert(!ClipLineToRect(x1,y1,x2,y2,map));
    auto withheld=CalculatePanel(800,600,false,true,true,{0,0,800,600},0);
    assert(!withheld.valid);
    assert(!ProjectScreen({0,0,0},{}).valid);
    assert((!Rect{0,0,-10,20}.Valid()));
}
