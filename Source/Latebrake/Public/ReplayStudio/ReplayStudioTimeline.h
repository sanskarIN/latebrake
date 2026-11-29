#pragma once
#include "ReplayStudio/ReplayStudioTypes.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <memory>
#include <new>
#include <utility>

namespace latebrake::studio {

struct TimelineReceipt final {
    Reject status=Reject::InvalidFrame;
    std::size_t retained=0;
    std::uint64_t newestFrame=0;
    bool accepted=false;
};

// Immutable-snapshot-friendly chronological window backed by a bounded ring.
// Allocate the fixed-capacity ring on first accepted evidence, not on the
// caller stack. Subsequent recording and reset do not allocate. Actor order
// remains stable; this timeline never owns simulation state.
class Timeline final {
public:
    Timeline() noexcept = default;
    // Preserve independent value semantics; checked callers can use CopyInto.
    Timeline(const Timeline& other)
        : frames_(other.frames_ ? std::make_unique<Storage>(*other.frames_) : nullptr),
          oldest_(other.oldest_), size_(other.size_), refusals_(other.refusals_),
          lastReject_(other.lastReject_) {}
    Timeline& operator=(const Timeline& other) {
        if(this!=&other) {
            Timeline copy(other);
            Swap(copy);
        }
        return *this;
    }
    Timeline(Timeline&& other) noexcept { Swap(other); }
    Timeline& operator=(Timeline&& other) noexcept {
        if(this!=&other) {
            Timeline moved(std::move(other));
            Swap(moved);
        }
        return *this;
    }
    void Reset() noexcept {
        if(frames_) frames_->fill(Frame{});
        oldest_=0;
        size_=0;
        refusals_=0;
        lastReject_=Reject::None;
    }
    std::size_t Size() const noexcept {return size_;}
    bool HasPlayback() const noexcept {return size_>=2;}
    std::uint64_t Refusals() const noexcept {return refusals_;}
    Reject LastReject() const noexcept {return lastReject_;}
    const Frame* At(std::size_t index) const noexcept {
        if(index>=size_) return nullptr;
        return &(*frames_)[(oldest_+index)%MaximumSamples];
    }
    const Frame* First() const noexcept {return At(0);}
    const Frame* Last() const noexcept {return size_==0?nullptr:At(size_-1);}
    TimeRange Range() const noexcept {
        return HasPlayback() ? TimeRange{First()->activeSeconds,Last()->activeSeconds}:
            TimeRange{};
    }
    TimelineReceipt Record(const Frame& frame) noexcept {
        Reject bad=ValidateFrame(frame);
        if(bad==Reject::None && size_!=0)
            bad=ValidateTransition(*Last(),frame);
        if(bad!=Reject::None) return Refuse(bad);
        if(!frames_) {
            frames_.reset(new(std::nothrow) Storage{});
            if(!frames_) return Refuse(Reject::CapacityExceeded);
        }
        if(size_<MaximumSamples) {
            (*frames_)[(oldest_+size_)%MaximumSamples]=frame;
            ++size_;
        } else {
            (*frames_)[oldest_]=frame;
            oldest_=(oldest_+1u)%MaximumSamples;
        }
        lastReject_=Reject::None;
        return {Reject::None,size_,frame.sourceFrame,true};
    }
    // For an engine pause/teleport/session boundary, a caller must start a
    // fresh timeline. Appending past the boundary is deliberately rejected.
    Observation Evaluate(double seconds) const noexcept {
        Observation result{};
        if(!HasPlayback() || !Finite(seconds) ||
           seconds<First()->activeSeconds || seconds>Last()->activeSeconds)
            return result;
        std::size_t low=0, high=size_-1;
        while(low<high) {
            const std::size_t middle=low+(high-low)/2;
            if(At(middle)->activeSeconds<seconds) low=middle+1;
            else high=middle;
        }
        const std::size_t highIndex=low;
        const std::size_t lowIndex=highIndex==0?0:highIndex-1;
        const Frame& a=*At(lowIndex);
        const Frame& b=*At(highIndex);
        const double dt=b.activeSeconds-a.activeSeconds;
        double fraction=0.0;
        if(lowIndex!=highIndex) {
            if(!Finite(dt) || dt<=TimeEpsilon || dt>MaximumDeltaSeconds)
                return {};
            fraction=(seconds-a.activeSeconds)/dt;
            if(!Finite(fraction)||fraction<0.0||fraction>1.0) return {};
        }
        result.attempt=a.attempt;
        result.revision=a.revision;
        result.seconds=seconds;
        result.lowerFrame=a.sourceFrame;
        result.upperFrame=b.sourceFrame;
        for(std::size_t i=0; i<CarCount; ++i) {
            const auto& x=a.cars[i];
            const auto& y=b.cars[i];
            if(x.actor!=y.actor) return {};
            auto& z=result.cars[i];
            z=x;
            z.position=x.position+(y.position-x.position)*fraction;
            z.velocity=x.velocity+(y.velocity-x.velocity)*fraction;
            z.headingRadians=BlendHeading(x.headingRadians,y.headingRadians,fraction);
            z.steering=x.steering+fraction*(y.steering-x.steering);
            z.throttle=x.throttle+fraction*(y.throttle-x.throttle);
            z.brake=x.brake+fraction*(y.brake-x.brake);
            z.roadConfidence=std::min(x.roadConfidence,y.roadConfidence);
        }
        result.valid=true;
        result.valid=ValidObservation(result);
        return result;
    }
    std::optional<std::size_t> LowerBound(double seconds) const noexcept {
        if(size_==0||!Finite(seconds)) return std::nullopt;
        std::size_t left=0,right=size_;
        while(left<right) {
            const std::size_t middle=left+(right-left)/2;
            if(At(middle)->activeSeconds<seconds) left=middle+1;
            else right=middle;
        }
        return left<size_?std::optional<std::size_t>{left}:std::nullopt;
    }
    std::optional<std::size_t> FindFrame(std::uint64_t sourceFrame) const noexcept {
        if(size_==0||sourceFrame==0) return std::nullopt;
        std::size_t left=0,right=size_;
        while(left<right) {
            const std::size_t middle=left+(right-left)/2;
            if(At(middle)->sourceFrame<sourceFrame) left=middle+1;
            else right=middle;
        }
        if(left<size_&&At(left)->sourceFrame==sourceFrame) return left;
        return std::nullopt;
    }
    bool CopyInto(Timeline& destination) const noexcept {
        if(this==&destination) return true;
        // Make the copy before changing the destination; an allocation
        // failure must never discard a separate existing review.
        Timeline candidate;
        for(std::size_t i=0;i<size_;++i)
            if(!candidate.Record(*At(i)).accepted) return false;
        destination.Swap(candidate);
        return true;
    }
private:
    using Storage=std::array<Frame,MaximumSamples>;
    TimelineReceipt Refuse(Reject bad) noexcept {
        if(refusals_!=std::numeric_limits<std::uint64_t>::max()) ++refusals_;
        lastReject_=bad;
        return {bad,size_,Last()?Last()->sourceFrame:0,false};
    }
    void Swap(Timeline& other) noexcept {
        using std::swap;
        frames_.swap(other.frames_);
        swap(oldest_,other.oldest_);
        swap(size_,other.size_);
        swap(refusals_,other.refusals_);
        swap(lastReject_,other.lastReject_);
    }
    std::unique_ptr<Storage> frames_{};
    std::size_t oldest_=0;
    std::size_t size_=0;
    std::uint64_t refusals_=0;
    Reject lastReject_=Reject::None;
};

} // namespace latebrake::studio
