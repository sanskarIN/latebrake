#pragma once
#include "ReplayStudio/ReplayStudioTraffic.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace latebrake::studio {

struct FrameSearchRecord final {
    double seconds=0.0;
    std::uint64_t sourceFrame=0;
    std::array<double,CarCount> speedKmh{};
    std::array<double,CarCount> braking{};
    std::array<double,CarCount> steeringMagnitude{};
    std::array<double,CarCount> roadConfidence{};
    std::array<double,PairCount> pairGapCm{};
    bool valid=false;
};

struct FrameSearchQuery final {
    TimeRange time{};
    bool filterTime=false;
    int focusSlot=-1;
    int otherSlot=-1;
    double minimumSpeedKmh=0.0;
    double maximumSpeedKmh=540.0;
    double minimumBrake=0.0;
    double minimumSteering=0.0;
    double maximumPairGapCm=2'000'000.0;
    double minimumRoadConfidence=0.8;
    std::uint64_t earliestFrame=0;
    std::uint64_t latestFrame=std::numeric_limits<std::uint64_t>::max();
    bool requirePhysicalEvidence=true;
};

inline bool ValidFrameSearchQuery(const FrameSearchQuery& q) noexcept {
    return (!q.filterTime||q.time.Valid()) &&
        (q.focusSlot==-1||ValidSlot(q.focusSlot)) &&
        (q.otherSlot==-1||ValidSlot(q.otherSlot)) &&
        (q.otherSlot==-1||(q.focusSlot>=0&&q.focusSlot!=q.otherSlot)) &&
        Finite(q.minimumSpeedKmh)&&Finite(q.maximumSpeedKmh) &&
        q.minimumSpeedKmh>=0.0 && q.maximumSpeedKmh>=q.minimumSpeedKmh &&
        q.maximumSpeedKmh<=540.0 &&
        Finite(q.minimumBrake)&&q.minimumBrake>=0.0&&q.minimumBrake<=1.0 &&
        Finite(q.minimumSteering)&&q.minimumSteering>=0.0&&q.minimumSteering<=1.0 &&
        Finite(q.maximumPairGapCm)&&q.maximumPairGapCm>=0.0&&
        q.maximumPairGapCm<=2'000'000.0 &&
        Finite(q.minimumRoadConfidence) && q.minimumRoadConfidence>=0.8 &&
        q.minimumRoadConfidence<=1.0 && q.latestFrame>=q.earliestFrame &&
        q.requirePhysicalEvidence;
}

struct FrameSearchResult final {
    std::size_t index=0;
    std::uint64_t sourceFrame=0;
    double seconds=0.0;
    int focusSlot=-1;
    double speedKmh=0.0;
    double brake=0.0;
    double steeringMagnitude=0.0;
    double pairGapCm=0.0;
    bool hasPairGap=false;
};

inline constexpr std::size_t MaximumSearchResults=128;
struct FrameSearchPage final {
    bool valid=false;
    std::array<FrameSearchResult,MaximumSearchResults> rows{};
    std::size_t count=0;
    std::size_t matchedTotal=0;
    std::size_t nextOffset=0;
    bool hasMore=false;
    bool authoritative=false;
};

class FrameIndex final {
public:
    bool Rebuild(const Timeline& timeline) noexcept {
        Reset();
        if(timeline.Size()==0) return false;
        const auto* first=timeline.First();
        attempt_=first->attempt;
        revision_=first->revision;
        for(std::size_t i=0;i<timeline.Size();++i) {
            const Frame* frame=timeline.At(i);
            if(ValidateFrame(*frame)!=Reject::None ||
               frame->attempt!=attempt_||frame->revision!=revision_)
                {Reset();return false;}
            if(i>0&&ValidateTransition(*timeline.At(i-1),*frame)!=Reject::None)
                {Reset();return false;}
            FrameSearchRecord record;
            record.valid=true;
            record.seconds=frame->activeSeconds;
            record.sourceFrame=frame->sourceFrame;
            for(std::size_t slot=0;slot<CarCount;++slot) {
                const auto& car=frame->cars[slot];
                record.speedKmh[slot]=SpeedKmh(Length(car.velocity));
                record.braking[slot]=car.brake;
                record.steeringMagnitude[slot]=std::abs(car.steering);
                record.roadConfidence[slot]=car.roadConfidence;
            }
            std::size_t pair=0;
            for(std::size_t a=0;a<CarCount;++a)
                for(std::size_t b=a+1;b<CarCount;++b)
                    record.pairGapCm[pair++]=Distance(
                        frame->cars[a].position,frame->cars[b].position);
            records_[i]=record;
            ++size_;
        }
        return true;
    }
    void Reset() noexcept {
        size_=0;
        attempt_=0;
        revision_=0;
        records_={};
    }
    std::size_t Size() const noexcept {return size_;}
    std::uint64_t Attempt() const noexcept {return attempt_;}
    const FrameSearchRecord* At(std::size_t index) const noexcept {
        return index<size_?&records_[index]:nullptr;
    }
    bool Matches(const FrameSearchRecord& record,
        const FrameSearchQuery& query) const noexcept {
        if(!record.valid||!ValidFrameSearchQuery(query))return false;
        if(record.sourceFrame<query.earliestFrame ||
           record.sourceFrame>query.latestFrame ||
           (query.filterTime&&!query.time.Contains(record.seconds)))return false;
        if(query.focusSlot<0) {
            // A query without a chosen focus only searches the clock or
            // frame-index range. It cannot manufacture a generic 'car'.
            return query.otherSlot<0 && query.minimumSpeedKmh==0.0 &&
                query.maximumSpeedKmh==540.0 && query.minimumBrake==0.0 &&
                query.minimumSteering==0.0 &&
                query.minimumRoadConfidence==0.8 &&
                query.maximumPairGapCm==2'000'000.0;
        }
        const auto slot=static_cast<std::size_t>(query.focusSlot);
        if(record.speedKmh[slot]<query.minimumSpeedKmh ||
           record.speedKmh[slot]>query.maximumSpeedKmh ||
           record.braking[slot]<query.minimumBrake ||
           record.steeringMagnitude[slot]<query.minimumSteering ||
           record.roadConfidence[slot]<query.minimumRoadConfidence)return false;
        if(query.otherSlot>=0) {
            const int first=std::min(query.focusSlot,query.otherSlot);
            const int second=std::max(query.focusSlot,query.otherSlot);
            const std::size_t pair=PairIndex(first,second);
            if(pair==PairCount || record.pairGapCm[pair]>query.maximumPairGapCm)
                return false;
        }
        return true;
    }
    FrameSearchPage Query(const FrameSearchQuery& query,
        std::size_t skip=0,std::size_t limit=MaximumSearchResults) const noexcept {
        FrameSearchPage page;
        if(size_==0||!ValidFrameSearchQuery(query)||
           limit==0||limit>MaximumSearchResults) return page;
        page.valid=true;
        page.nextOffset=skip;
        for(std::size_t i=0;i<size_;++i) {
            const auto& record=records_[i];
            if(!Matches(record,query))continue;
            const std::size_t matched=page.matchedTotal++;
            if(matched<skip || page.count==limit)continue;
            auto& row=page.rows[page.count++];
            row.index=i;
            row.seconds=record.seconds;
            row.sourceFrame=record.sourceFrame;
            row.focusSlot=query.focusSlot;
            if(query.focusSlot>=0) {
                const auto slot=static_cast<std::size_t>(query.focusSlot);
                row.speedKmh=record.speedKmh[slot];
                row.brake=record.braking[slot];
                row.steeringMagnitude=record.steeringMagnitude[slot];
            }
            if(query.otherSlot>=0) {
                const int first=std::min(query.focusSlot,query.otherSlot);
                const int second=std::max(query.focusSlot,query.otherSlot);
                row.pairGapCm=record.pairGapCm[PairIndex(first,second)];
                row.hasPairGap=true;
            }
        }
        page.nextOffset=std::min(page.matchedTotal,skip+page.count);
        page.hasMore=page.nextOffset<page.matchedTotal;
        return page;
    }
    std::optional<FrameSearchResult> Nearest(double seconds,
        const FrameSearchQuery& query) const noexcept {
        if(!Finite(seconds)||size_==0||!ValidFrameSearchQuery(query))
            return std::nullopt;
        std::optional<FrameSearchResult> nearest;
        double distance=std::numeric_limits<double>::infinity();
        for(std::size_t i=0;i<size_;++i) {
            if(!Matches(records_[i],query))continue;
            double current=std::abs(records_[i].seconds-seconds);
            if(current<distance) {
                distance=current;
                nearest=QueryByIndex(i,query);
            }
        }
        return nearest;
    }
private:
    FrameSearchResult QueryByIndex(std::size_t index,
        const FrameSearchQuery& query) const noexcept {
        const auto& r=records_[index];
        FrameSearchResult row{};
        row.index=index;
        row.sourceFrame=r.sourceFrame;
        row.seconds=r.seconds;
        row.focusSlot=query.focusSlot;
        if(query.focusSlot>=0) {
            const auto slot=static_cast<std::size_t>(query.focusSlot);
            row.speedKmh=r.speedKmh[slot];
            row.brake=r.braking[slot];
            row.steeringMagnitude=r.steeringMagnitude[slot];
        }
        if(query.otherSlot>=0) {
            row.hasPairGap=true;
            row.pairGapCm=r.pairGapCm[PairIndex(std::min(query.focusSlot,query.otherSlot),
                                               std::max(query.focusSlot,query.otherSlot))];
        }
        return row;
    }
    std::array<FrameSearchRecord,MaximumSamples> records_{};
    std::size_t size_=0;
    std::uint64_t attempt_=0;
    std::uint64_t revision_=0;
};

} // namespace latebrake::studio
