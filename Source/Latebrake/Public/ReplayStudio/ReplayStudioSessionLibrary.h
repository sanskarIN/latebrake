#pragma once
#include "ReplayStudio/ReplayStudioComparison.h"
#include "ReplayStudio/ReplayStudioArchive.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <span>
#include <utility>

namespace latebrake::studio {

// Offline review collection. Imported sessions never enter the GameMode,
// never hold pawn references, and cannot be switched into native authority.
inline constexpr std::size_t MaximumLibrarySessions=8;

enum class LibraryStatus : std::uint8_t {
    Added, Duplicate, Full, InvalidInput, InvalidArchive,
    AllocationFailure, InvalidIndex, EvictionRequired
};

struct LibraryEntry final {
    bool valid=false;
    std::uint64_t key=0;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::uint64_t firstFrame=0;
    std::uint64_t lastFrame=0;
    std::uint64_t acceptedFrames=0;
    QualityGrade quality=QualityGrade::NoEvidence;
    double firstSeconds=0.0;
    double lastSeconds=0.0;
    std::uint32_t archiveChecksum=0;
    bool imported=true;
    bool officialRecord=false;
};

struct LibraryReceipt final {
    bool accepted=false;
    LibraryStatus status=LibraryStatus::InvalidInput;
    std::uint64_t key=0;
    std::size_t count=0;
    bool evicted=false;
    bool gameDataChanged=false;
};

// Compare the decoded evidence rather than CRCs. A CRC appended to its
// message makes CRC(message || CRC(message)) a fixed residue, and two
// distinct recordings may otherwise appear equal. This comparison also
// avoids making raw bytes persist in the in-memory review library.
inline bool SameRecordingCar(const CarSample& a,
    const CarSample& b) noexcept {
    return a.actor==b.actor &&
        a.position.x==b.position.x && a.position.y==b.position.y &&
        a.position.z==b.position.z &&
        a.velocity.x==b.velocity.x && a.velocity.y==b.velocity.y &&
        a.velocity.z==b.velocity.z &&
        a.headingRadians==b.headingRadians &&
        a.steering==b.steering && a.throttle==b.throttle &&
        a.brake==b.brake && a.roadConfidence==b.roadConfidence &&
        a.physicalBodyObserved==b.physicalBodyObserved &&
        a.roadContactObserved==b.roadContactObserved &&
        a.engineClockRunning==b.engineClockRunning;
}
inline bool SameRecordingFrames(const Timeline& a,
    const Timeline& b) noexcept {
    if(a.Size()!=b.Size())return false;
    for(std::size_t i=0;i<a.Size();++i) {
        const auto& x=*a.At(i),&y=*b.At(i);
        if(x.attempt!=y.attempt||x.revision!=y.revision||
           x.sourceFrame!=y.sourceFrame||
           x.activeSeconds!=y.activeSeconds||
           x.deltaSeconds!=y.deltaSeconds||
           x.allSixActorsObserved!=y.allSixActorsObserved||
           x.sourceOnly!=y.sourceOnly)return false;
        for(std::size_t c=0;c<CarCount;++c)
            if(!SameRecordingCar(x.cars[c],y.cars[c]))return false;
    }
    return true;
}

class SessionLibrary final {
public:
    SessionLibrary() noexcept {Reset();}
    void Reset() noexcept {
        for(auto& slot:sessions_)slot.reset();
        entries_={};
        count_=0;
        nextKey_=1;
        selected_=0;
        revision_=0;
    }
    std::size_t Size() const noexcept {return count_;}
    std::uint64_t Revision() const noexcept {return revision_;}
    const LibraryEntry* At(std::size_t index) const noexcept {
        return index<count_?&entries_[index]:nullptr;
    }
    const Session* Review(std::size_t index) const noexcept {
        return index<count_?sessions_[index].get():nullptr;
    }
    const Session* Selected() const noexcept {return Review(selected_);}
    std::size_t SelectedIndex() const noexcept {return selected_;}
    bool Select(std::size_t index) noexcept {
        if(index>=count_)return false;
        selected_=index;
        ++revision_;
        return true;
    }
    LibraryReceipt Import(std::span<const std::uint8_t> bytes,
        bool allowEvictOldest=false) noexcept {
        LibraryReceipt result;
        result.count=count_;
        if(bytes.size()<ArchiveHeaderBytes+4||
           bytes.size()>MaximumArchiveBytes) {
            result.status=LibraryStatus::InvalidInput;return result;
        }
        // The final four bytes are a stored checksum, not part of the
        // message being protected. The decoded frame comparison below
        // decides actual identity; this digest is advisory metadata.
        const auto crc=ArchiveChecksum(bytes.first(bytes.size()-4));
        if(count_==MaximumLibrarySessions&&!allowEvictOldest) {
            result.status=LibraryStatus::EvictionRequired;return result;
        }
        std::unique_ptr<Session> imported(new(std::nothrow) Session{});
        if(!imported) {
            result.status=LibraryStatus::AllocationFailure;return result;
        }
        if(!imported->LoadArchive(bytes)||!imported->Imported()||
           !imported->Readout().valid||!imported->Frames().HasPlayback()) {
            result.status=LibraryStatus::InvalidArchive;return result;
        }
        const auto& readout=imported->Readout();
        const auto& timeline=imported->Frames();
        const std::uint64_t key=nextKey_;
        if(key==0||key==std::numeric_limits<std::uint64_t>::max()) {
            result.status=LibraryStatus::Full;return result;
        }
        for(std::size_t i=0;i<count_;++i) {
            if(SameRecordingFrames(sessions_[i]->Frames(),timeline)) {
                result.status=LibraryStatus::Duplicate;return result;
            }
        }
        if(count_==MaximumLibrarySessions) {
            sessions_[0].reset();
            for(std::size_t i=1;i<count_;++i) {
                sessions_[i-1]=std::move(sessions_[i]);
                entries_[i-1]=entries_[i];
            }
            entries_[count_-1]={};
            --count_;
            if(selected_>0)--selected_;
            result.evicted=true;
        }
        const std::size_t insert=count_++;
        entries_[insert]={true,key,readout.attempt,readout.revision,
            timeline.First()->sourceFrame,timeline.Last()->sourceFrame,
            readout.acceptedFrames,readout.quality,readout.firstSeconds,
            readout.lastSeconds,crc,true,false};
        sessions_[insert]=std::move(imported);
        selected_=insert;
        ++nextKey_;
        ++revision_;
        result.status=LibraryStatus::Added;
        result.accepted=true;
        result.key=key;
        result.count=count_;
        return result;
    }
    bool Remove(std::uint64_t key) noexcept {
        if(key==0)return false;
        for(std::size_t i=0;i<count_;++i) {
            if(entries_[i].key!=key)continue;
            sessions_[i].reset();
            for(std::size_t j=i+1;j<count_;++j) {
                sessions_[j-1]=std::move(sessions_[j]);
                entries_[j-1]=entries_[j];
            }
            sessions_[count_-1].reset();
            entries_[--count_]={};
            selected_=count_==0?0:std::min(selected_,count_-1);
            ++revision_;
            return true;
        }
        return false;
    }
    SessionComparison Compare(std::uint64_t firstKey,
        std::uint64_t secondKey) const noexcept {
        const Session *a=nullptr,*b=nullptr;
        for(std::size_t i=0;i<count_;++i) {
            if(entries_[i].key==firstKey)a=sessions_[i].get();
            if(entries_[i].key==secondKey)b=sessions_[i].get();
        }
        if(!a||!b||firstKey==secondKey)return {};
        return CompareSessions(*a,*b);
    }
    HistoricalSeries History() const noexcept {
        if(count_==0)return {};
        std::array<SessionReadout,MaximumLibrarySessions> readouts{};
        for(std::size_t i=0;i<count_;++i)
            readouts[i]=sessions_[i]->Readout();
        return SummarizeSessions(std::span(readouts).first(count_));
    }
private:
    std::array<std::unique_ptr<Session>,MaximumLibrarySessions> sessions_{};
    std::array<LibraryEntry,MaximumLibrarySessions> entries_{};
    std::size_t count_=0;
    std::size_t selected_=0;
    std::uint64_t nextKey_=1;
    std::uint64_t revision_=0;
};

} // namespace latebrake::studio
