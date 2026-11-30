#pragma once
#include "ReplayStudio/ReplayStudioTimeline.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <string_view>

namespace latebrake::studio {

inline constexpr std::size_t ClipTitleBytes=64;
inline constexpr std::size_t ClipUndoDepth=16;

inline bool ValidTitle(std::string_view text) noexcept {
    if(text.empty() || text.size()>=ClipTitleBytes)return false;
    if(text.front()==' '||text.back()==' ')return false;
    for(const unsigned char c:text) {
        if(c<0x20||c>0x7e||c=='<'||c=='>'||c=='\\')return false;
    }
    return true;
}

struct Clip final {
    std::uint64_t id=0;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::uint64_t firstFrame=0;
    std::uint64_t lastFrame=0;
    TimeRange range{};
    int focus=0;
    double speed=1.0;
    std::array<char,ClipTitleBytes> title{};
    bool valid=false;
    bool simulationAuthority=false;
    bool releaseApproved=false;
    std::string_view Title() const noexcept {
        std::size_t length=0;
        while(length<title.size()&&title[length])++length;
        return {title.data(),length};
    }
    bool SetTitle(std::string_view text) noexcept {
        if(!ValidTitle(text))return false;
        title.fill('\0');
        std::copy(text.begin(),text.end(),title.begin());
        return true;
    }
    double EditedDuration() const noexcept {
        return range.Valid()?range.Duration()/speed:0.0;
    }
};

inline bool ValidClip(const Clip& clip,const Timeline& timeline) noexcept {
    if(!clip.valid||clip.simulationAuthority||clip.releaseApproved ||
       clip.id==0||clip.attempt==0||clip.revision==0 ||
       clip.firstFrame==0||clip.lastFrame<=clip.firstFrame ||
       !clip.range.Valid() || !ValidSlot(clip.focus) ||
       !Finite(clip.speed)||clip.speed<0.125||clip.speed>4.0 ||
       !ValidTitle(clip.Title()) || !timeline.HasPlayback())return false;
    if(clip.attempt!=timeline.First()->attempt ||
       clip.revision!=timeline.First()->revision ||
       clip.range.start<timeline.First()->activeSeconds ||
       clip.range.end>timeline.Last()->activeSeconds)return false;
    const auto first=timeline.FindFrame(clip.firstFrame);
    const auto last=timeline.FindFrame(clip.lastFrame);
    if(!first||!last||*first>=*last)return false;
    return std::abs(timeline.At(*first)->activeSeconds-clip.range.start)<=TimeEpsilon &&
        std::abs(timeline.At(*last)->activeSeconds-clip.range.end)<=TimeEpsilon;
}

struct ClipSequence final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::size_t count=0;
    std::uint64_t nextId=1;
    std::array<Clip,MaximumClips> clips{};
    const Clip* At(std::size_t index) const noexcept {
        return index<count?&clips[index]:nullptr;
    }
    double DurationSeconds() const noexcept {
        double total=0.0;
        for(std::size_t i=0;i<count;++i)total+=clips[i].EditedDuration();
        return total;
    }
};

inline bool ValidClipSequence(const ClipSequence& sequence,
    const Timeline& timeline) noexcept {
    if(!sequence.valid || !timeline.HasPlayback() ||
       sequence.attempt!=timeline.First()->attempt ||
       sequence.revision!=timeline.First()->revision ||
       sequence.count>MaximumClips || sequence.nextId==0)return false;
    double total=0.0;
    std::uint64_t highestId=0;
    for(std::size_t i=0;i<sequence.count;++i) {
        const Clip& clip=sequence.clips[i];
        if(!ValidClip(clip,timeline))return false;
        total+=clip.EditedDuration();
        highestId=std::max(highestId,clip.id);
        for(std::size_t j=0;j<i;++j)
            if(sequence.clips[j].id==clip.id) return false;
    }
    return Finite(total)&&total<=MaximumSeconds &&
        sequence.nextId>highestId;
}

struct ClipActionReceipt final {
    bool accepted=false;
    Reject reason=Reject::InvalidAction;
    std::size_t count=0;
    std::uint64_t changedId=0;
    bool gameplayChanged=false;
};

class ClipEditor final {
public:
    ClipEditor() noexcept = default;
    ClipEditor(const ClipEditor&) = delete;
    ClipEditor& operator=(const ClipEditor&) = delete;
    ClipEditor(ClipEditor&&) noexcept = default;
    ClipEditor& operator=(ClipEditor&&) noexcept = default;
    bool Bind(const Timeline& timeline) noexcept {
        Reset();
        if(!timeline.HasPlayback())return false;
        sequence_.valid=true;
        sequence_.attempt=timeline.First()->attempt;
        sequence_.revision=timeline.First()->revision;
        return true;
    }
    void Reset() noexcept {
        sequence_={};
        undo_.reset();
        redo_.reset();
        undoCount_=0;
        redoCount_=0;
        editVersion_=0;
    }
    const ClipSequence& Read() const noexcept {return sequence_;}
    std::uint64_t EditVersion() const noexcept {return editVersion_;}
    std::size_t UndoCount() const noexcept {return undoCount_;}
    std::size_t RedoCount() const noexcept {return redoCount_;}
    ClipActionReceipt Insert(const Timeline& timeline,
        std::size_t index,std::uint64_t firstFrame,std::uint64_t lastFrame,
        int focus,std::string_view title) noexcept {
        if(!Compatible(timeline)||index>sequence_.count||
           sequence_.count>=MaximumClips||!ValidSlot(focus)||
           !ValidTitle(title)||sequence_.nextId==
               std::numeric_limits<std::uint64_t>::max())return RejectAction();
        const auto first=timeline.FindFrame(firstFrame);
        const auto last=timeline.FindFrame(lastFrame);
        if(!first||!last||*first>=*last)return RejectAction();
        Clip clip;
        clip.id=sequence_.nextId;
        clip.attempt=sequence_.attempt;
        clip.revision=sequence_.revision;
        clip.firstFrame=firstFrame;
        clip.lastFrame=lastFrame;
        clip.range={timeline.At(*first)->activeSeconds,
                    timeline.At(*last)->activeSeconds};
        clip.focus=focus;
        clip.valid=true;
        if(!clip.SetTitle(title)||!ValidClip(clip,timeline))return RejectAction();
        ClipSequence candidate=sequence_;
        for(std::size_t i=candidate.count;i>index;--i)
            candidate.clips[i]=candidate.clips[i-1];
        candidate.clips[index]=clip;
        ++candidate.count;
        ++candidate.nextId;
        return Commit(candidate,timeline,clip.id);
    }
    ClipActionReceipt Remove(const Timeline& timeline,std::size_t index) noexcept {
        if(!Compatible(timeline)||index>=sequence_.count)return RejectAction();
        ClipSequence candidate=sequence_;
        const std::uint64_t id=candidate.clips[index].id;
        for(std::size_t i=index+1;i<candidate.count;++i)
            candidate.clips[i-1]=candidate.clips[i];
        candidate.clips[--candidate.count]={};
        return Commit(candidate,timeline,id);
    }
    ClipActionReceipt Move(const Timeline& timeline,
        std::size_t from,std::size_t to) noexcept {
        if(!Compatible(timeline)||from>=sequence_.count||
           to>=sequence_.count||from==to)return RejectAction();
        ClipSequence candidate=sequence_;
        Clip moving=candidate.clips[from];
        if(from<to)
            for(std::size_t i=from;i<to;++i)candidate.clips[i]=candidate.clips[i+1];
        else
            for(std::size_t i=from;i>to;--i)candidate.clips[i]=candidate.clips[i-1];
        candidate.clips[to]=moving;
        return Commit(candidate,timeline,moving.id);
    }
    ClipActionReceipt Rename(const Timeline& timeline,
        std::size_t index,std::string_view name) noexcept {
        if(!Compatible(timeline)||index>=sequence_.count||
           !ValidTitle(name))return RejectAction();
        if(sequence_.clips[index].Title()==name)return RejectAction();
        ClipSequence candidate=sequence_;
        if(!candidate.clips[index].SetTitle(name))return RejectAction();
        return Commit(candidate,timeline,candidate.clips[index].id);
    }
    ClipActionReceipt SetFocus(const Timeline& timeline,
        std::size_t index,int focus) noexcept {
        if(!Compatible(timeline)||index>=sequence_.count||
           !ValidSlot(focus)||sequence_.clips[index].focus==focus)
            return RejectAction();
        ClipSequence candidate=sequence_;
        candidate.clips[index].focus=focus;
        return Commit(candidate,timeline,candidate.clips[index].id);
    }
    ClipActionReceipt SetRate(const Timeline& timeline,
        std::size_t index,double rate) noexcept {
        if(!Compatible(timeline)||index>=sequence_.count||
           !Finite(rate)||rate<0.125||rate>4.0||
           sequence_.clips[index].speed==rate)return RejectAction();
        ClipSequence candidate=sequence_;
        candidate.clips[index].speed=rate;
        return Commit(candidate,timeline,candidate.clips[index].id);
    }
    ClipActionReceipt Trim(const Timeline& timeline,std::size_t index,
        std::uint64_t firstFrame,std::uint64_t lastFrame) noexcept {
        if(!Compatible(timeline)||index>=sequence_.count)return RejectAction();
        const auto first=timeline.FindFrame(firstFrame);
        const auto last=timeline.FindFrame(lastFrame);
        if(!first||!last||*first>=*last)return RejectAction();
        ClipSequence candidate=sequence_;
        Clip& clip=candidate.clips[index];
        if(clip.firstFrame==firstFrame&&clip.lastFrame==lastFrame)
            return RejectAction();
        clip.firstFrame=firstFrame;
        clip.lastFrame=lastFrame;
        clip.range={timeline.At(*first)->activeSeconds,
                    timeline.At(*last)->activeSeconds};
        return Commit(candidate,timeline,clip.id);
    }
    ClipActionReceipt Split(const Timeline& timeline,std::size_t index,
        std::uint64_t splitFrame) noexcept {
        if(!Compatible(timeline)||index>=sequence_.count||
           sequence_.count>=MaximumClips||sequence_.nextId==
               std::numeric_limits<std::uint64_t>::max())return RejectAction();
        const auto split=timeline.FindFrame(splitFrame);
        const Clip& original=sequence_.clips[index];
        if(!split||splitFrame<=original.firstFrame||
           splitFrame>=original.lastFrame)return RejectAction();
        ClipSequence candidate=sequence_;
        for(std::size_t i=candidate.count;i>index+1;--i)
            candidate.clips[i]=candidate.clips[i-1];
        Clip left=original;
        Clip right=original;
        left.lastFrame=splitFrame;
        left.range.end=timeline.At(*split)->activeSeconds;
        right.id=candidate.nextId++;
        right.firstFrame=splitFrame;
        right.range.start=timeline.At(*split)->activeSeconds;
        candidate.clips[index]=left;
        candidate.clips[index+1]=right;
        ++candidate.count;
        return Commit(candidate,timeline,right.id);
    }
    ClipActionReceipt Duplicate(const Timeline& timeline,
        std::size_t index) noexcept {
        if(!Compatible(timeline)||index>=sequence_.count||
           sequence_.count>=MaximumClips||sequence_.nextId==
               std::numeric_limits<std::uint64_t>::max())return RejectAction();
        ClipSequence candidate=sequence_;
        for(std::size_t i=candidate.count;i>index+1;--i)
            candidate.clips[i]=candidate.clips[i-1];
        candidate.clips[index+1]=candidate.clips[index];
        candidate.clips[index+1].id=candidate.nextId++;
        ++candidate.count;
        return Commit(candidate,timeline,candidate.clips[index+1].id);
    }
    ClipActionReceipt Undo(const Timeline& timeline) noexcept {
        if(!Compatible(timeline)||undoCount_==0)return RejectAction();
        if(!undo_)return RejectAction();
        const auto previous=(*undo_)[undoCount_-1];
        if(!ValidClipSequence(previous,timeline))return RejectAction();
        if(!Push(redo_,redoCount_,sequence_))return RejectAction();
        sequence_=previous;
        --undoCount_;
        ++editVersion_;
        return {true,Reject::None,sequence_.count,0,false};
    }
    ClipActionReceipt Redo(const Timeline& timeline) noexcept {
        if(!Compatible(timeline)||redoCount_==0)return RejectAction();
        if(!redo_)return RejectAction();
        const auto next=(*redo_)[redoCount_-1];
        if(!ValidClipSequence(next,timeline))return RejectAction();
        if(!Push(undo_,undoCount_,sequence_))return RejectAction();
        sequence_=next;
        --redoCount_;
        ++editVersion_;
        return {true,Reject::None,sequence_.count,0,false};
    }
    bool Restore(const ClipSequence& snapshot,const Timeline& timeline) noexcept {
        // The sequence validator checks both uniqueness and monotonic
        // next-ID high-water. A restored snapshot may never reuse an ID.
        if(!ValidClipSequence(snapshot,timeline))return false;
        sequence_=snapshot;
        undo_.reset();
        redo_.reset();
        undoCount_=redoCount_=0;
        ++editVersion_;
        return true;
    }
private:
    bool Compatible(const Timeline& timeline) const noexcept {
        return ValidClipSequence(sequence_,timeline);
    }
    ClipActionReceipt RejectAction() const noexcept {
        return {false,Reject::InvalidAction,sequence_.count,0,false};
    }
    using History=std::array<ClipSequence,ClipUndoDepth>;
    static bool Push(std::unique_ptr<History>& history,
        std::size_t& count,const ClipSequence& item) noexcept {
        if(!history) {
            history.reset(new(std::nothrow) History{});
            if(!history)return false;
        }
        if(count<ClipUndoDepth)(*history)[count++]=item;
        else {
            for(std::size_t i=1;i<ClipUndoDepth;++i)
                (*history)[i-1]=(*history)[i];
            (*history)[ClipUndoDepth-1]=item;
        }
        return true;
    }
    ClipActionReceipt Commit(const ClipSequence& candidate,
        const Timeline& timeline,std::uint64_t id) noexcept {
        if(!ValidClipSequence(candidate,timeline))return RejectAction();
        if(!Push(undo_,undoCount_,sequence_))return RejectAction();
        redo_.reset();
        redoCount_=0;
        sequence_=candidate;
        ++editVersion_;
        return {true,Reject::None,sequence_.count,id,false};
    }
    ClipSequence sequence_{};
    std::unique_ptr<History> undo_{};
    std::unique_ptr<History> redo_{};
    std::size_t undoCount_=0;
    std::size_t redoCount_=0;
    std::uint64_t editVersion_=0;
};

} // namespace latebrake::studio
