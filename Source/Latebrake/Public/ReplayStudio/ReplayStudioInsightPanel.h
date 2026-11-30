#pragma once
#include "ReplayStudio/ReplayStudioInsightDeck.h"
#include "ReplayStudio/ReplayStudioGeometry.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::studio {

inline constexpr std::size_t InsightPageCapacity=4;

enum class InsightPanelAction : std::uint8_t {
    None, PreviousPage, NextPage, SelectCard, Close
};

struct InsightPanelControl final {
    InsightPanelAction action=InsightPanelAction::None;
    Rect bounds{};
    int index=-1;
    bool enabled=false;
};

struct InsightPanelLayout final {
    bool valid=false;
    bool touch=false;
    bool compact=false;
    std::uint64_t attempt=0;
    std::size_t page=0;
    std::size_t pageCount=0;
    std::size_t visibleCards=0;
    Rect viewport{};
    Rect panel{};
    Rect heading{};
    Rect footer{};
    std::array<InsightPanelControl,InsightPageCapacity> cards{};
    std::array<InsightPanelControl,3> controls{};
    bool overlapsReserved=false;
    bool changesViewport=false;
};

inline bool ValidInsightPanelLayout(const InsightPanelLayout& layout) noexcept {
    if(!layout.valid||layout.attempt==0||!layout.panel.Valid()||
       !layout.viewport.Valid()||!layout.panel.Within(layout.viewport)||
       !layout.heading.Within(layout.panel)||!layout.footer.Within(layout.panel)||
       layout.visibleCards>InsightPageCapacity||
       layout.pageCount==0||layout.page>=layout.pageCount||
       layout.overlapsReserved||layout.changesViewport)return false;
    for(std::size_t i=0;i<layout.visibleCards;++i) {
        const auto& card=layout.cards[i];
        if(!card.enabled||card.action!=InsightPanelAction::SelectCard||
           !card.bounds.Within(layout.panel))return false;
        if(i>0&&card.bounds.Overlaps(layout.cards[i-1].bounds))return false;
    }
    for(const auto& control:layout.controls)
        if(control.enabled&&!control.bounds.Within(layout.panel))return false;
    return true;
}

inline InsightPanelLayout CalculateInsightPanel(const InsightDeck& deck,
    double width,double height,bool touch,bool menuVisible,std::size_t page,
    Rect reserved={}) noexcept {
    InsightPanelLayout result;
    if(!deck.valid||deck.count==0||!menuVisible||
       !ValidViewport(width,height))return result;
    result.viewport={0,0,width,height};
    result.touch=touch;
    result.compact=touch||width<900.0||height<650.0;
    result.attempt=deck.attempt;
    result.pageCount=(deck.count+InsightPageCapacity-1)/InsightPageCapacity;
    if(page>=result.pageCount)return {};
    result.page=page;
    const double scale=std::clamp(std::min(width/1280.0,height/720.0),0.75,1.6);
    const double margin=std::max(8.0,12.0*scale);
    const double panelWidth=std::min(width-2*margin,
        (result.compact?520.0:620.0)*scale);
    const double panelHeight=std::min(height-2*margin,
        (result.compact?420.0:560.0)*scale);
    if(panelWidth<310.0||panelHeight<260.0)return {};
    const double x=result.compact?margin:width-panelWidth-margin;
    const double y=margin;
    result.panel={x,y,panelWidth,panelHeight};
    if(reserved.Valid()&&result.panel.Overlaps(reserved)) {
        // Prefer the opposite edge, and reject if neither placement works.
        const double alternate=reserved.x-panelWidth-margin;
        const double right=reserved.Right()+margin;
        if(alternate>=margin)
            result.panel.x=alternate;
        else if(right+panelWidth<=width-margin)
            result.panel.x=right;
        else return {};
        if(result.panel.Overlaps(reserved))return {};
    }
    const double padding=std::max(8.0,12.0*scale);
    const double bodyWidth=panelWidth-2*padding;
    const double headHeight=std::clamp(32.0*scale,25.0,55.0);
    const double footerHeight=std::clamp(44.0*scale,40.0,70.0);
    result.heading={result.panel.x+padding,result.panel.y+padding,
        bodyWidth,headHeight};
    result.footer={result.panel.x+padding,
        result.panel.Bottom()-padding-footerHeight,bodyWidth,footerHeight};
    const double top=result.heading.Bottom()+padding;
    const double available=result.footer.y-top-padding;
    const std::size_t first=page*InsightPageCapacity;
    result.visibleCards=std::min(InsightPageCapacity,deck.count-first);
    if(result.visibleCards==0||available<result.visibleCards*48.0)return {};
    const double gap=std::max(6.0,8.0*scale);
    const double cardHeight=(available-
        (static_cast<double>(result.visibleCards)-1.0)*gap)/
        static_cast<double>(result.visibleCards);
    if(cardHeight<42.0)return {};
    for(std::size_t i=0;i<result.visibleCards;++i) {
        auto& control=result.cards[i];
        control.action=InsightPanelAction::SelectCard;
        control.index=static_cast<int>(first+i);
        control.enabled=deck.cards[first+i].valid;
        control.bounds={result.panel.x+padding,top+
            static_cast<double>(i)*(cardHeight+gap),bodyWidth,cardHeight};
    }
    const double closeWidth=std::max(65.0,bodyWidth*0.22);
    const double navWidth=std::max(65.0,(bodyWidth-closeWidth-2*gap)/2);
    result.controls[0]={InsightPanelAction::PreviousPage,
        {result.footer.x,result.footer.y,navWidth,result.footer.height},
        -1,page>0};
    result.controls[1]={InsightPanelAction::NextPage,
        {result.footer.x+navWidth+gap,result.footer.y,navWidth,
         result.footer.height},-1,page+1<result.pageCount};
    result.controls[2]={InsightPanelAction::Close,
        {result.footer.Right()-closeWidth,result.footer.y,closeWidth,
         result.footer.height},-1,true};
    result.valid=true;
    if(!ValidInsightPanelLayout(result))return {};
    return result;
}

struct InsightPointerAction final {
    bool consumed=false;
    InsightPanelAction action=InsightPanelAction::None;
    int card=-1;
    bool gameplayInputDispatched=false;
};

inline InsightPointerAction HitInsightPanel(const InsightPanelLayout& layout,
    double x,double y) noexcept {
    InsightPointerAction result;
    if(!ValidInsightPanelLayout(layout)||!Finite(x)||!Finite(y)||
       !layout.panel.Contains(x,y))return result;
    result.consumed=true;
    for(const auto& control:layout.controls) {
        if(control.enabled&&control.bounds.Contains(x,y)) {
            result.action=control.action;
            return result;
        }
    }
    for(std::size_t i=0;i<layout.visibleCards;++i) {
        const auto& card=layout.cards[i];
        if(card.enabled&&card.bounds.Contains(x,y)) {
            result.action=InsightPanelAction::SelectCard;
            result.card=card.index;
            return result;
        }
    }
    return result;
}

struct InsightPanelState final {
    bool valid=false;
    bool visible=false;
    std::uint64_t attempt=0;
    std::uint64_t lastSequence=0;
    std::size_t page=0;
    int selected=-1;
    bool touch=false;
    bool gameActionIssued=false;
};

class InsightPanelController final {
public:
    void Reset() noexcept {state_={};}
    InsightPanelState State() const noexcept{return state_;}
    bool Bind(const InsightDeck& deck,bool visible,bool touch) noexcept {
        if(!visible||!deck.valid||deck.count==0) {
            Reset();return false;
        }
        if(!state_.valid||state_.attempt!=deck.attempt) {
            state_={};
            state_.valid=true;
            state_.attempt=deck.attempt;
            state_.selected=-1;
        }
        state_.visible=visible;
        state_.touch=touch;
        return true;
    }
    bool Act(const InsightPointerAction& click,
        const InsightDeck& deck,std::uint64_t sequence,
        bool focused,bool resultsOpen) noexcept {
        if(!state_.valid||!state_.visible||!deck.valid||
           state_.attempt!=deck.attempt||sequence==0||
           sequence<=state_.lastSequence||!click.consumed||
           !focused||!resultsOpen)return false;
        auto next=state_;
        const std::size_t pages=(deck.count+InsightPageCapacity-1)/
            InsightPageCapacity;
        switch(click.action) {
        case InsightPanelAction::PreviousPage:
            if(next.page==0)return false;
            --next.page;next.selected=-1;break;
        case InsightPanelAction::NextPage:
            if(next.page+1>=pages)return false;
            ++next.page;next.selected=-1;break;
        case InsightPanelAction::SelectCard:
            if(click.card<0||static_cast<std::size_t>(click.card)>=deck.count||
               !deck.cards[static_cast<std::size_t>(click.card)].valid||
               static_cast<std::size_t>(click.card)/InsightPageCapacity!=next.page)
                return false;
            next.selected=click.card;break;
        case InsightPanelAction::Close:
            next.visible=false;next.selected=-1;break;
        case InsightPanelAction::None:return false;
        }
        next.lastSequence=sequence;
        state_=next;
        return true;
    }
    void OnFocusLost() noexcept {state_.selected=-1;}
    void OnMenuClosed() noexcept {Reset();}
private:
    InsightPanelState state_{};
};

} // namespace latebrake::studio
