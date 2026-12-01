#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioInsightPanel.h"
#include <cassert>
#include <cmath>
#include <limits>
#include <random>
using namespace latebrake::studio;
int main() {
    const auto deck=MakeInsightDeck(fixture::MakeTimeline(100),0);
    assert(deck.valid);
    assert(!CalculateInsightPanel({},1280,720,false,true,0).valid);
    assert(!CalculateInsightPanel(deck,1280,720,false,false,0).valid);
    assert(!CalculateInsightPanel(deck,300,300,false,true,0).valid);
    assert(!CalculateInsightPanel(deck,1280,720,false,true,99).valid);
    auto panel=CalculateInsightPanel(deck,1600,900,false,true,0);
    assert(panel.valid);
    assert(ValidInsightPanelLayout(panel));
    assert(!panel.compact);
    assert(panel.visibleCards>0);
    assert(!panel.changesViewport);
    assert(!panel.overlapsReserved);
    auto hit=HitInsightPanel(panel,panel.cards[0].bounds.x+10,
        panel.cards[0].bounds.y+10);
    assert(hit.consumed);
    assert(hit.action==InsightPanelAction::SelectCard);
    assert(hit.card==0);
    assert(!hit.gameplayInputDispatched);
    auto outside=HitInsightPanel(panel,0,0);
    assert(!outside.consumed);
    assert(!HitInsightPanel(panel,std::numeric_limits<double>::quiet_NaN(),1).consumed);
    auto close=HitInsightPanel(panel,panel.controls[2].bounds.x+10,
        panel.controls[2].bounds.y+10);
    assert(close.consumed);
    assert(close.action==InsightPanelAction::Close);
    InsightPanelController controller;
    assert(!controller.Bind({},true,false));
    assert(controller.Bind(deck,true,false));
    assert(controller.State().valid);
    assert(!controller.Act(hit,deck,1,false,true));
    assert(!controller.Act(hit,deck,1,true,false));
    assert(controller.Act(hit,deck,1,true,true));
    assert(controller.State().selected==0);
    assert(!controller.Act(hit,deck,1,true,true));
    controller.OnFocusLost();
    assert(controller.State().selected==-1);
    assert(controller.Act(close,deck,2,true,true));
    assert(!controller.State().visible);
    assert(!controller.Act(hit,deck,3,true,true));
    controller.OnMenuClosed();
    assert(!controller.State().valid);
    auto mobile=CalculateInsightPanel(deck,390,844,true,true,0);
    assert(mobile.valid);
    assert(mobile.compact);
    assert(ValidInsightPanelLayout(mobile));
    assert(mobile.touch);
    assert(!mobile.controls[0].enabled);
    auto lots=deck;
    lots.count=10;
    for(std::size_t i=0;i<lots.count;++i) {
        lots.cards[i]=lots.cards[0];
        lots.cards[i].valid=true;
    }
    auto pageOne=CalculateInsightPanel(lots,1440,900,false,true,1);
    assert(pageOne.valid);
    assert(pageOne.pageCount==3);
    assert(pageOne.visibleCards==4);
    assert(pageOne.cards[0].index==4);
    auto last=CalculateInsightPanel(lots,1440,900,false,true,2);
    assert(last.valid);
    assert(last.visibleCards==2);
    assert(!last.controls[1].enabled);
    InsightPanelController nav;
    assert(nav.Bind(lots,true,false));
    auto next=HitInsightPanel(CalculateInsightPanel(lots,1440,900,false,true,0),
        pageOne.panel.x+20,pageOne.panel.y+20);
    next={true,InsightPanelAction::NextPage,-1,false};
    assert(nav.Act(next,lots,1,true,true));
    assert(nav.State().page==1);
    assert(nav.Act(next,lots,2,true,true));
    assert(nav.State().page==2);
    assert(!nav.Act(next,lots,3,true,true));
    auto select=InsightPointerAction{true,InsightPanelAction::SelectCard,8,false};
    assert(nav.Act(select,lots,3,true,true));
    assert(nav.State().selected==8);
    std::mt19937 random(2026);
    for(int test=0;test<1000;++test) {
        const double width=360.0+static_cast<double>(random()%3000);
        const double height=320.0+static_cast<double>(random()%1600);
        auto layout=CalculateInsightPanel(lots,width,height,test%2==0,true,0);
        if(layout.valid) {
            assert(ValidInsightPanelLayout(layout));
            for(std::size_t i=0;i<layout.visibleCards;++i)
                assert(layout.cards[i].bounds.Within(layout.panel));
        }
    }
}
