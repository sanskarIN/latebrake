#pragma once
#include "ReplayStudio/ReplayStudioTimeline.h"
#include "ReplayStudio/ReplayStudioEvents.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

namespace latebrake::studio {

// A source-indexed scrubber. Neither wall-clock nor user input can change a
// live simulation clock. The replay's immutable timestamp sequence is the
// sole time authority for this component.
enum class ScrubMode : std::uint8_t {
    Seconds, Samples, SourceFrames, Fraction, Event, Beginning, End
};
enum class SnapPolicy : std::uint8_t { Exact, Backward, Forward, Nearest };
enum class ScrubError : std::uint8_t {
    None, NoSource, InvalidInput, OutOfRange, SourceMissing,
    StaleSession, Disabled, NoEvent
};
struct ScrubPosition final {
    bool valid=false;
    std::uint64_t sourceFrame=0;
    std::size_t index=0;
    double seconds=0.0;
    double fraction=0.0;
    double distanceToSourceSeconds=0.0;
    bool exactSource=false;
    bool sampleClamped=false;
};
struct ScrubRequest final {
    ScrubMode mode=ScrubMode::Seconds;
    SnapPolicy policy=SnapPolicy::Nearest;
    double number=0.0;
    std::uint64_t frame=0;
    std::size_t index=0;
    std::uint64_t expectedAttempt=0;
    std::uint64_t expectedRevision=0;
};
struct ScrubReceipt final {
    bool accepted=false;
    ScrubError error=ScrubError::NoSource;
    ScrubPosition position{};
    std::uint64_t rejected=0;
};
inline bool ValidScrubPosition(const ScrubPosition& p,const Timeline& frames) noexcept {
    if(!p.valid||p.index>=frames.Size()||!Finite(p.seconds)||
       !Finite(p.fraction)||p.fraction<0||p.fraction>1||
       !Finite(p.distanceToSourceSeconds)||p.distanceToSourceSeconds<0)return false;
    const auto* f=frames.At(p.index);
    if(!f||f->sourceFrame!=p.sourceFrame)return false;
    return p.seconds>=frames.First()->activeSeconds &&
           p.seconds<=frames.Last()->activeSeconds;
}
class ScrubController final {
public:
    void Reset() noexcept {cursor_={};attempt_=revision_=0;enabled_=false;rejected_=0;}
    bool Bind(const Timeline& source,bool inputEnabled) noexcept {
        Reset();
        if(!source.HasPlayback())return false;
        attempt_=source.First()->attempt;
        revision_=source.First()->revision;
        enabled_=inputEnabled;
        cursor_=MakeSample(source,0,source.First()->activeSeconds,false);
        return true;
    }
    void SetEnabled(bool enabled) noexcept {enabled_=enabled;}
    bool Enabled() const noexcept {return enabled_;}
    ScrubPosition Position() const noexcept {return cursor_;}
    ScrubReceipt Seek(const Timeline& source,ScrubRequest request) noexcept {
        if(!Matches(source))return Fail(ScrubError::StaleSession);
        if(!enabled_)return Fail(ScrubError::Disabled);
        if((request.expectedAttempt&&request.expectedAttempt!=attempt_)||
           (request.expectedRevision&&request.expectedRevision!=revision_))
            return Fail(ScrubError::StaleSession);
        ScrubPosition next;
        switch(request.mode) {
        case ScrubMode::Beginning:
            next=MakeSample(source,0,source.First()->activeSeconds,false);break;
        case ScrubMode::End:
            next=MakeSample(source,source.Size()-1,source.Last()->activeSeconds,false);break;
        case ScrubMode::Samples:
            if(request.index>=source.Size())return Fail(ScrubError::OutOfRange);
            next=MakeSample(source,request.index,source.At(request.index)->activeSeconds,false);
            break;
        case ScrubMode::SourceFrames: {
            if(request.frame==0)return Fail(ScrubError::InvalidInput);
            auto exact=source.FindFrame(request.frame);
            if(exact)next=MakeSample(source,*exact,source.At(*exact)->activeSeconds,false);
            else {
                if(request.policy==SnapPolicy::Exact)return Fail(ScrubError::SourceMissing);
                auto left=FindSourceInsertion(source,request.frame);
                if(!left)return Fail(ScrubError::SourceMissing);
                auto chosen=ChooseFrameIndex(source,request.frame,*left,request.policy);
                if(!chosen)return Fail(ScrubError::OutOfRange);
                next=MakeSample(source,*chosen,source.At(*chosen)->activeSeconds,true);
            }
            break;
        }
        case ScrubMode::Fraction: {
            if(!Finite(request.number)||request.number<0||request.number>1)
                return Fail(ScrubError::InvalidInput);
            const double seconds=source.First()->activeSeconds+
                request.number*(source.Last()->activeSeconds-source.First()->activeSeconds);
            auto r=TimePosition(source,seconds,request.policy);
            if(!r)return Fail(ScrubError::OutOfRange);
            next=*r;break;
        }
        case ScrubMode::Seconds: {
            auto r=TimePosition(source,request.number,request.policy);
            if(!r)return Fail(Finite(request.number)?ScrubError::OutOfRange:ScrubError::InvalidInput);
            next=*r;break;
        }
        case ScrubMode::Event:
            return Fail(ScrubError::NoEvent);
        }
        if(!ValidScrubPosition(next,source))return Fail(ScrubError::SourceMissing);
        cursor_=next;
        return {true,ScrubError::None,cursor_,rejected_};
    }
    ScrubReceipt Step(const Timeline& source,int displacement) noexcept {
        if(displacement==0)return Fail(ScrubError::InvalidInput);
        if(!Matches(source))return Fail(ScrubError::StaleSession);
        if(!enabled_)return Fail(ScrubError::Disabled);
        const auto at=static_cast<std::int64_t>(cursor_.index);
        const auto delta=static_cast<std::int64_t>(displacement);
        const auto target=at+delta;
        if(target<0||target>=static_cast<std::int64_t>(source.Size()))
            return Fail(ScrubError::OutOfRange);
        return Seek(source,{ScrubMode::Samples,SnapPolicy::Exact,0.0,0,
            static_cast<std::size_t>(target),attempt_,revision_});
    }
    ScrubReceipt JumpEvent(const Timeline& source,const EventJournal& events,
                           std::size_t eventIndex,SnapPolicy policy=SnapPolicy::Nearest) noexcept {
        if(!Matches(source))return Fail(ScrubError::StaleSession);
        if(!enabled_)return Fail(ScrubError::Disabled);
        const auto* event=events.At(eventIndex);
        if(!event||!event->valid||event->attempt!=attempt_)
            return Fail(ScrubError::NoEvent);
        return Seek(source,{ScrubMode::Seconds,policy,event->seconds,0,0,attempt_,revision_});
    }
    bool Matches(const Timeline& source) const noexcept {
        return cursor_.valid&&source.HasPlayback()&&
            source.First()->attempt==attempt_&&source.First()->revision==revision_&&
            ValidScrubPosition(cursor_,source);
    }
    std::uint64_t Refusals() const noexcept {return rejected_;}
private:
    static ScrubPosition MakeSample(const Timeline& source,std::size_t index,
                                    double target,bool clamped) noexcept {
        const auto* f=source.At(index);
        if(!f)return {};
        const auto range=source.Range();
        double fraction=(target-range.start)/range.Duration();
        fraction=Clamp01(fraction);
        return {true,f->sourceFrame,index,target,fraction,
                std::abs(target-f->activeSeconds),
                std::abs(target-f->activeSeconds)<=TimeEpsilon,!clamped?false:true};
    }
    static std::optional<std::size_t> FindSourceInsertion(
        const Timeline& source,std::uint64_t frame) noexcept {
        if(source.Size()==0)return std::nullopt;
        std::size_t first=0,last=source.Size();
        while(first<last) {
            const auto m=first+(last-first)/2;
            if(source.At(m)->sourceFrame<frame)first=m+1;
            else last=m;
        }
        return first;
    }
    static std::optional<std::size_t> ChooseFrameIndex(const Timeline& source,
        std::uint64_t frame,std::size_t insertion,SnapPolicy policy) noexcept {
        if(policy==SnapPolicy::Forward)return insertion<source.Size()?std::optional<std::size_t>(insertion):std::nullopt;
        if(policy==SnapPolicy::Backward)return insertion>0?std::optional<std::size_t>(insertion-1):std::nullopt;
        if(policy==SnapPolicy::Nearest) {
            if(insertion==0)return 0;
            if(insertion>=source.Size())return source.Size()-1;
            const auto a=source.At(insertion-1)->sourceFrame;
            const auto b=source.At(insertion)->sourceFrame;
            return frame-a<=b-frame?insertion-1:insertion;
        }
        return std::nullopt;
    }
    static std::optional<ScrubPosition> TimePosition(const Timeline& source,double seconds,SnapPolicy policy) noexcept {
        if(!Finite(seconds)||seconds<source.First()->activeSeconds||
           seconds>source.Last()->activeSeconds)return std::nullopt;
        const auto found=source.LowerBound(seconds);
        if(!found)return std::nullopt;
        const std::size_t upper=*found;
        const auto* high=source.At(upper);
        const bool exact=std::abs(high->activeSeconds-seconds)<=TimeEpsilon;
        if(policy==SnapPolicy::Exact && !exact)return std::nullopt;
        std::size_t chosen=upper;
        if(!exact && upper>0) {
            if(policy==SnapPolicy::Backward)chosen=upper-1;
            else if(policy==SnapPolicy::Nearest) {
                const double left=seconds-source.At(upper-1)->activeSeconds;
                const double right=high->activeSeconds-seconds;
                if(left<=right)chosen=upper-1;
            }
        }
        return MakeSample(source,chosen,seconds,false);
    }
    ScrubReceipt Fail(ScrubError error) noexcept {
        if(rejected_!=std::numeric_limits<std::uint64_t>::max())++rejected_;
        return {false,error,cursor_,rejected_};
    }
    ScrubPosition cursor_{};
    std::uint64_t attempt_=0,revision_=0,rejected_=0;
    bool enabled_=false;
};

} // namespace latebrake::studio
