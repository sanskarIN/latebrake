#pragma once
#include "ReplayStudio/ReplayStudioTrails.h"
#include "ReplayStudio/ReplayStudioAccessibility.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

// A tiny, bounded viewport cache for static replay thumbnails. It holds
// only source observations and computed map markers. No texture, GPU object,
// actor pointer or hardware frame may leak through this cache.
inline constexpr std::size_t MaximumPreviewCacheEntries=24;

struct PreviewKey final {
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::uint64_t sourceFrame=0;
    int focus=0;
    Rect viewport{};
};
inline bool SamePreviewKey(PreviewKey a,PreviewKey b) noexcept {
    return a.attempt==b.attempt&&a.revision==b.revision&&
        a.sourceFrame==b.sourceFrame&&a.focus==b.focus&&
        a.viewport.x==b.viewport.x&&a.viewport.y==b.viewport.y&&
        a.viewport.width==b.viewport.width&&
        a.viewport.height==b.viewport.height;
}

struct PreviewThumbnail final {
    bool valid=false;
    PreviewKey key{};
    double activeSeconds=0.0;
    double focusSpeedKmh=0.0;
    double focusBrake=0.0;
    ReplayMapMarkers markers{};
    bool qualityApproved=false;
    bool sceneMutated=false;
    bool gameplayAuthority=false;
};

struct PreviewCacheStats final {
    std::uint64_t hits=0;
    std::uint64_t misses=0;
    std::uint64_t invalidRequests=0;
    std::uint64_t evictions=0;
    std::uint64_t generation=0;
    std::size_t retained=0;
    bool allocatesGpuResources=false;
};

class PreviewCache final {
public:
    void Reset() noexcept {
        items_={};
        recentlyUsed_={};
        count_=0;
        clock_=0;
        ownerAttempt_=0;
        ownerRevision_=0;
        stats_={};
    }
    PreviewCache() noexcept {Reset();}
    PreviewCacheStats Statistics() const noexcept {
        auto read=stats_;
        read.retained=count_;
        return read;
    }
    const PreviewThumbnail* Lookup(const PreviewKey& key) const noexcept {
        for(std::size_t i=0;i<count_;++i)
            if(SamePreviewKey(key,items_[i].key))return &items_[i];
        return nullptr;
    }
    PreviewThumbnail Fetch(const Timeline& timeline,
        std::uint64_t sourceFrame,int focus,Rect map,
        bool sourceQualityValid=true) noexcept {
        PreviewThumbnail result;
        if(!timeline.HasPlayback()||!map.Valid()||
           !ValidSlot(focus)||sourceFrame==0) {
            ++stats_.invalidRequests;return result;
        }
        const Frame* first=timeline.First();
        if(ownerAttempt_!=first->attempt || ownerRevision_!=first->revision) {
            Invalidate();
            ownerAttempt_=first->attempt;
            ownerRevision_=first->revision;
        }
        auto index=timeline.FindFrame(sourceFrame);
        if(!index) {++stats_.invalidRequests;return result;}
        const Frame* exact=timeline.At(*index);
        PreviewKey key{first->attempt,first->revision,sourceFrame,focus,map};
        for(std::size_t i=0;i<count_;++i) {
            if(SamePreviewKey(key,items_[i].key)) {
                ++stats_.hits;
                recentlyUsed_[i]=NextClock();
                return items_[i];
            }
        }
        ++stats_.misses;
        const auto observed=timeline.Evaluate(exact->activeSeconds);
        if(!ValidObservation(observed)) {
            ++stats_.invalidRequests;return result;
        }
        const auto markers=BuildReplayMapMarkers(observed,map,focus);
        if(!markers.valid) {
            ++stats_.invalidRequests;return result;
        }
        result.valid=true;
        result.key=key;
        result.activeSeconds=exact->activeSeconds;
        result.markers=markers;
        result.focusSpeedKmh=SpeedKmh(Length(
            observed.cars[static_cast<std::size_t>(focus)].velocity));
        result.focusBrake=observed.cars[static_cast<std::size_t>(focus)].brake;
        result.qualityApproved=sourceQualityValid;
        const std::size_t slot=EvictionSlot();
        items_[slot]=result;
        recentlyUsed_[slot]=NextClock();
        return result;
    }
    void Invalidate() noexcept {
        items_={};
        recentlyUsed_={};
        count_=0;
        clock_=0;
        ++stats_.generation;
    }
    void OnFocusLost() noexcept {
        // Cached raw positions belong to an active local review only.
        Invalidate();
    }
private:
    std::uint64_t NextClock() noexcept {
        if(clock_==std::numeric_limits<std::uint64_t>::max()) {
            const auto count=count_;
            std::array<std::size_t,MaximumPreviewCacheEntries> order{};
            for(std::size_t i=0;i<count;++i)order[i]=i;
            std::sort(order.begin(),order.begin()+static_cast<std::ptrdiff_t>(count),
                [&](std::size_t a,std::size_t b){
                    return recentlyUsed_[a]<recentlyUsed_[b];
                });
            for(std::size_t i=0;i<count;++i)
                recentlyUsed_[order[i]]=i+1;
            clock_=count;
        }
        return ++clock_;
    }
    std::size_t EvictionSlot() noexcept {
        if(count_<MaximumPreviewCacheEntries)return count_++;
        std::size_t least=0;
        for(std::size_t i=1;i<count_;++i)
            if(recentlyUsed_[i]<recentlyUsed_[least])least=i;
        ++stats_.evictions;
        return least;
    }
    std::array<PreviewThumbnail,MaximumPreviewCacheEntries> items_{};
    std::array<std::uint64_t,MaximumPreviewCacheEntries> recentlyUsed_{};
    std::size_t count_=0;
    std::uint64_t clock_=0;
    std::uint64_t ownerAttempt_=0;
    std::uint64_t ownerRevision_=0;
    PreviewCacheStats stats_{};
};

} // namespace latebrake::studio
