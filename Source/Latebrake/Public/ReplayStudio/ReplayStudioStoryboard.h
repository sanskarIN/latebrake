#pragma once
#include "ReplayStudio/ReplayStudioGeometry.h"
#include "ReplayStudio/ReplayStudioMontage.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::studio {

struct StoryboardCard final {
    bool valid=false;
    std::uint64_t clipId=0;
    int focusSlot=-1;
    double durationSeconds=0.0;
    double sourceStartSeconds=0.0;
    bool selected=false;
    std::size_t absoluteIndex=0;
    Rect bounds{};
    std::array<char,ClipTitleBytes> title{};
};

struct StoryboardPage final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::size_t page=0;
    std::size_t totalPages=0;
    std::size_t selectedIndex=0;
    std::size_t visibleCount=0;
    std::array<StoryboardCard,MaximumVisibleClipCards> cards{};
    Rect bounds{};
    Rect previousPageButton{};
    Rect nextPageButton{};
    bool canPrevious=false;
    bool canNext=false;
    bool gameplayChanges=false;
};

inline StoryboardPage BuildStoryboard(const ClipSequence& clips,
    const Timeline& timeline,Rect bounds,std::size_t page,
    std::size_t selectedIndex=0) noexcept {
    StoryboardPage result;
    if(!bounds.Valid()||bounds.width<240.0||bounds.height<45.0||
       !ValidClipSequence(clips,timeline)||clips.count==0||
       selectedIndex>=clips.count)return result;
    result.attempt=clips.attempt;
    result.totalPages=(clips.count+MaximumVisibleClipCards-1)/MaximumVisibleClipCards;
    if(page>=result.totalPages)return result;
    result.page=page;
    result.selectedIndex=selectedIndex;
    result.bounds=bounds;
    const std::size_t start=page*MaximumVisibleClipCards;
    result.visibleCount=std::min(MaximumVisibleClipCards,clips.count-start);
    const double buttonWidth=32.0;
    const double margin=4.0;
    result.previousPageButton={bounds.x,bounds.y,buttonWidth,bounds.height};
    result.nextPageButton={bounds.Right()-buttonWidth,bounds.y,
        buttonWidth,bounds.height};
    const double contentLeft=bounds.x+buttonWidth+margin;
    const double contentWidth=bounds.width-2*(buttonWidth+margin);
    const double cardGap=3.0;
    const double cardWidth=(contentWidth-cardGap*(result.visibleCount-1))/
        static_cast<double>(result.visibleCount);
    if(cardWidth<12.0)return {};
    for(std::size_t i=0;i<result.visibleCount;++i) {
        const auto& clip=clips.clips[start+i];
        auto& card=result.cards[i];
        card.valid=true;
        card.clipId=clip.id;
        card.absoluteIndex=start+i;
        card.focusSlot=clip.focus;
        card.durationSeconds=clip.EditedDuration();
        card.sourceStartSeconds=clip.range.start;
        card.selected=start+i==selectedIndex;
        card.bounds={contentLeft+i*(cardWidth+cardGap),bounds.y,
            cardWidth,bounds.height};
        card.title=clip.title;
        if(!card.bounds.Within(bounds))return {};
    }
    result.canPrevious=page>0;
    result.canNext=page+1<result.totalPages;
    result.valid=true;
    return result;
}

enum class StoryboardAction : std::uint8_t {
    None, PreviousPage, NextPage, SelectClip
};

struct StoryboardHit final {
    bool consumed=false;
    StoryboardAction action=StoryboardAction::None;
    std::size_t absoluteIndex=0;
    std::uint64_t clipId=0;
};

inline StoryboardHit HitStoryboard(const StoryboardPage& page,
    double x,double y) noexcept {
    StoryboardHit result;
    if(!page.valid||!page.bounds.Contains(x,y))return result;
    result.consumed=true;
    if(page.previousPageButton.Contains(x,y)) {
        if(page.canPrevious)result.action=StoryboardAction::PreviousPage;
        return result;
    }
    if(page.nextPageButton.Contains(x,y)) {
        if(page.canNext)result.action=StoryboardAction::NextPage;
        return result;
    }
    for(std::size_t i=0;i<page.visibleCount;++i) {
        const auto& card=page.cards[i];
        if(card.valid&&card.bounds.Contains(x,y)) {
            result.action=StoryboardAction::SelectClip;
            result.absoluteIndex=card.absoluteIndex;
            result.clipId=card.clipId;
            return result;
        }
    }
    return result;
}

class StoryboardController final {
public:
    void Reset() noexcept {page_=0;selected_=0;boundAttempt_=0;}
    bool Bind(const ClipSequence& clips,const Timeline& timeline) noexcept {
        Reset();
        if(!ValidClipSequence(clips,timeline)||clips.count==0)return false;
        boundAttempt_=clips.attempt;
        return true;
    }
    bool Navigate(const StoryboardHit& hit,const ClipSequence& clips,
        const Timeline& timeline) noexcept {
        if(!hit.consumed||!ValidClipSequence(clips,timeline)||
           boundAttempt_!=clips.attempt||clips.count==0)return false;
        const auto pages=(clips.count+MaximumVisibleClipCards-1)/MaximumVisibleClipCards;
        switch(hit.action) {
        case StoryboardAction::PreviousPage:
            if(page_==0)return false;
            --page_;
            return true;
        case StoryboardAction::NextPage:
            if(page_+1>=pages)return false;
            ++page_;
            return true;
        case StoryboardAction::SelectClip:
            if(hit.absoluteIndex>=clips.count||
               clips.clips[hit.absoluteIndex].id!=hit.clipId)return false;
            selected_=hit.absoluteIndex;
            page_=selected_/MaximumVisibleClipCards;
            return true;
        default:return false;
        }
    }
    StoryboardPage Present(const ClipSequence& clips,
        const Timeline& timeline,Rect bounds) noexcept {
        if(!ValidClipSequence(clips,timeline)||clips.count==0||
           clips.attempt!=boundAttempt_)return {};
        if(selected_>=clips.count)selected_=clips.count-1;
        const auto pages=(clips.count+MaximumVisibleClipCards-1)/MaximumVisibleClipCards;
        if(page_>=pages)page_=pages-1;
        return BuildStoryboard(clips,timeline,bounds,page_,selected_);
    }
private:
    std::size_t page_=0;
    std::size_t selected_=0;
    std::uint64_t boundAttempt_=0;
};

} // namespace latebrake::studio
