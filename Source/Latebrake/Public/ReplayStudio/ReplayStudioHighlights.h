#pragma once
#include "ReplayStudio/ReplayStudioEvents.h"
#include "ReplayStudio/ReplayStudioClips.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

inline constexpr std::size_t MaximumHighlightSuggestions=24;

struct HighlightPolicy final {
    double leadSeconds=0.60;
    double trailSeconds=0.90;
    double minimumClipSeconds=0.25;
    double maximumClipSeconds=6.0;
    double maximumOverlapFraction=0.65;
    double minimumEventConfidence=0.85;
    unsigned maximumHighlights=12;
    bool allowOfficialPassClaims=false;
};

inline bool ValidHighlightPolicy(HighlightPolicy p) noexcept {
    return Finite(p.leadSeconds)&&p.leadSeconds>=0.0&&p.leadSeconds<=4.0&&
        Finite(p.trailSeconds)&&p.trailSeconds>=0.0&&p.trailSeconds<=4.0&&
        Finite(p.minimumClipSeconds)&&p.minimumClipSeconds>=0.05&&
        p.minimumClipSeconds<=2.0&&
        Finite(p.maximumClipSeconds)&&p.maximumClipSeconds>=p.minimumClipSeconds&&
        p.maximumClipSeconds<=15.0&&
        Finite(p.maximumOverlapFraction)&&p.maximumOverlapFraction>=0.0&&
        p.maximumOverlapFraction<=1.0&&
        Finite(p.minimumEventConfidence)&&p.minimumEventConfidence>=0.8&&
        p.minimumEventConfidence<=1.0&&
        p.maximumHighlights>=1&&p.maximumHighlights<=MaximumHighlightSuggestions&&
        !p.allowOfficialPassClaims;
}

inline unsigned HighlightPriority(EventType event) noexcept {
    switch(event) {
    case EventType::ObservedTrafficSwap:return 8;
    case EventType::SideBySide:return 7;
    case EventType::CloseTraffic:return 6;
    case EventType::RelativeClosing:return 5;
    case EventType::BrakingOnset:return 4;
    case EventType::VelocityDiscontinuity:return 3;
    case EventType::HeavySteering:return 3;
    case EventType::AccelerationOnset:return 2;
    case EventType::LowRoadConfidence:return 1;
    }
    return 0;
}

struct HighlightSuggestion final {
    bool valid=false;
    EventType sourceEvent=EventType::BrakingOnset;
    std::uint64_t sourceFrame=0;
    double representativeSeconds=0.0;
    TimeRange range{};
    int focusSlot=-1;
    int otherSlot=-1;
    unsigned priority=0;
    double confidence=0.0;
    std::uint64_t firstFrame=0;
    std::uint64_t lastFrame=0;
    bool userApproved=false;
    bool officialCollisionEvidence=false;
    bool officialPositionChange=false;
};

inline bool ValidHighlight(const HighlightSuggestion& suggestion,
    const Timeline& timeline) noexcept {
    if(!suggestion.valid || !timeline.HasPlayback() ||
       !ValidSlot(suggestion.focusSlot)||
       (suggestion.otherSlot>=0&&!ValidSlot(suggestion.otherSlot))||
       suggestion.otherSlot==suggestion.focusSlot||
       suggestion.priority==0||suggestion.priority>8||
       !Finite(suggestion.confidence)||suggestion.confidence<0.0||
       suggestion.confidence>1.0||suggestion.firstFrame==0||
       suggestion.lastFrame<=suggestion.firstFrame||
       suggestion.officialCollisionEvidence||suggestion.officialPositionChange||
       !suggestion.range.Valid()||
       !suggestion.range.Contains(suggestion.representativeSeconds))return false;
    const auto start=timeline.FindFrame(suggestion.firstFrame);
    const auto end=timeline.FindFrame(suggestion.lastFrame);
    if(!start||!end||*start>=*end)return false;
    return std::abs(timeline.At(*start)->activeSeconds-
                    suggestion.range.start)<=TimeEpsilon&&
        std::abs(timeline.At(*end)->activeSeconds-
                 suggestion.range.end)<=TimeEpsilon;
}

struct HighlightList final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::size_t count=0;
    std::array<HighlightSuggestion,MaximumHighlightSuggestions> items{};
    std::uint64_t qualifiedEvents=0;
    std::uint64_t skippedEvents=0;
    bool officiallyRanked=false;
};

inline double HighlightOverlapFraction(TimeRange a,TimeRange b) noexcept {
    const auto overlap=Intersect(a,b);
    if(!overlap)return 0.0;
    const double minimum=std::min(a.Duration(),b.Duration());
    return minimum>0.0?overlap->Duration()/minimum:0.0;
}

inline HighlightList SuggestHighlights(const Timeline& timeline,
    const EventJournal& events,HighlightPolicy policy={}) noexcept {
    HighlightList result;
    if(!timeline.HasPlayback()||!ValidHighlightPolicy(policy))return result;
    result.valid=true;
    result.attempt=timeline.First()->attempt;
    for(std::size_t i=0;i<events.Size();++i) {
        const Event* event=events.At(i);
        if(!event||!ValidEvent(*event)||event->attempt!=result.attempt||
           event->confidence<policy.minimumEventConfidence) {
            ++result.skippedEvents;
            continue;
        }
        ++result.qualifiedEvents;
        const double desiredStart=std::max(timeline.First()->activeSeconds,
            event->seconds-policy.leadSeconds);
        const double desiredEnd=std::min(timeline.Last()->activeSeconds,
            event->seconds+policy.trailSeconds);
        const auto first=timeline.LowerBound(desiredStart);
        const auto afterEnd=timeline.LowerBound(desiredEnd);
        if(!first) {
            ++result.skippedEvents;
            continue;
        }
        std::size_t firstIndex=*first;
        std::size_t lastIndex=afterEnd?*afterEnd:timeline.Size()-1;
        if(lastIndex<=firstIndex ||
           timeline.At(lastIndex)->activeSeconds-
             timeline.At(firstIndex)->activeSeconds<policy.minimumClipSeconds) {
            ++result.skippedEvents;
            continue;
        }
        while(lastIndex>firstIndex &&
              timeline.At(lastIndex)->activeSeconds-
              timeline.At(firstIndex)->activeSeconds>policy.maximumClipSeconds)
            --lastIndex;
        if(lastIndex<=firstIndex ||
           timeline.At(lastIndex)->activeSeconds<event->seconds) {
            ++result.skippedEvents;
            continue;
        }
        HighlightSuggestion proposal;
        proposal.valid=true;
        proposal.sourceEvent=event->type;
        proposal.sourceFrame=event->sourceFrame;
        proposal.representativeSeconds=event->seconds;
        proposal.range={timeline.At(firstIndex)->activeSeconds,
            timeline.At(lastIndex)->activeSeconds};
        proposal.focusSlot=event->primary;
        proposal.otherSlot=event->other;
        proposal.priority=HighlightPriority(event->type);
        proposal.confidence=event->confidence;
        proposal.firstFrame=timeline.At(firstIndex)->sourceFrame;
        proposal.lastFrame=timeline.At(lastIndex)->sourceFrame;
        if(!ValidHighlight(proposal,timeline)) {
            ++result.skippedEvents;
            continue;
        }
        bool redundant=false;
        for(std::size_t j=0;j<result.count;++j) {
            if(result.items[j].focusSlot!=proposal.focusSlot)continue;
            if(HighlightOverlapFraction(result.items[j].range,proposal.range)>
               policy.maximumOverlapFraction) {
                if(result.items[j].priority>=proposal.priority) {
                    redundant=true;
                    break;
                }
                result.items[j]=proposal;
                redundant=true;
                break;
            }
        }
        if(redundant)continue;
        if(result.count<policy.maximumHighlights)
            result.items[result.count++]=proposal;
        else ++result.skippedEvents;
    }
    std::stable_sort(result.items.begin(),result.items.begin()+result.count,
        [](const HighlightSuggestion& a,const HighlightSuggestion& b) {
            if(a.representativeSeconds!=b.representativeSeconds)
                return a.representativeSeconds<b.representativeSeconds;
            return a.priority>b.priority;
        });
    return result;
}

inline bool AddSuggestedClip(ClipEditor& editor,
    const HighlightSuggestion& suggestion,const Timeline& timeline,
    bool userConfirmed) noexcept {
    if(!userConfirmed||!ValidHighlight(suggestion,timeline)||
       !editor.Read().valid)return false;
    const auto title=EventName(suggestion.sourceEvent);
    return editor.Insert(timeline,editor.Read().count,suggestion.firstFrame,
        suggestion.lastFrame,suggestion.focusSlot,title).accepted;
}

} // namespace latebrake::studio
