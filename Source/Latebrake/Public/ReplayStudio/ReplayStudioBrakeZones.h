#pragma once
#include "ReplayStudio/ReplayStudioTimeline.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

inline constexpr std::size_t BrakeZoneCapacity=96;

struct BrakeZoneSettings final {
    double entry=0.35;
    double release=0.16;
    double minimumSpeedKmh=12.0;
    double minimumDuration=0.10;
    double maximumCoastSeconds=0.15;
    double minimumRoadConfidence=0.81;
    bool Valid() const noexcept {
        return Finite(entry)&&entry>=0.20&&entry<=0.95&&
            Finite(release)&&release>=0.0&&release<=entry-0.05&&
            Finite(minimumSpeedKmh)&&minimumSpeedKmh>=0.0&&minimumSpeedKmh<=120.0&&
            Finite(minimumDuration)&&minimumDuration>=0.02&&minimumDuration<=2.0&&
            Finite(maximumCoastSeconds)&&maximumCoastSeconds>=0.0&&maximumCoastSeconds<=0.5&&
            Finite(minimumRoadConfidence)&&minimumRoadConfidence>=0.8&&
            minimumRoadConfidence<=1.0;
    }
};

struct BrakeZone final {
    bool valid=false;
    int slot=-1;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::uint64_t firstSourceFrame=0;
    std::uint64_t lastSourceFrame=0;
    double startSeconds=0.0;
    double endSeconds=0.0;
    double observedSeconds=0.0;
    double entrySpeedKmh=0.0;
    double exitSpeedKmh=0.0;
    double peakInput=0.0;
    double averageInput=0.0;
    double maximumDecelerationMps2=0.0;
    double observedDistanceMeters=0.0;
    double minimumConfidence=1.0;
    std::uint64_t contributingIntervals=0;
    bool hasInterpolatedBoundaries=false;
    bool knownOfficialBrakingZone=false;
    bool changedRaceOutcome=false;
};

struct BrakeZoneReview final {
    bool valid=false;
    int slot=-1;
    std::uint64_t attempt=0;
    double observedSeconds=0.0;
    double brakingSeconds=0.0;
    double brakingDistanceMeters=0.0;
    double highestDecelerationMps2=0.0;
    std::size_t accepted=0;
    std::size_t dropped=0;
    std::size_t skippedTooShort=0;
    std::size_t rejectedConfidence=0;
    std::size_t rejectedSpeed=0;
    std::array<BrakeZone,BrakeZoneCapacity> zones{};
    const BrakeZone* At(std::size_t index) const noexcept {
        return index<accepted?&zones[index]:nullptr;
    }
};

inline bool ValidBrakeZone(const BrakeZone& zone) noexcept {
    return zone.valid&&ValidSlot(zone.slot)&&zone.attempt!=0&&zone.revision!=0&&
        zone.firstSourceFrame!=0&&zone.lastSourceFrame>=zone.firstSourceFrame&&
        Finite(zone.startSeconds)&&Finite(zone.endSeconds)&&
        zone.endSeconds>zone.startSeconds&&
        Finite(zone.observedSeconds)&&zone.observedSeconds>0.0&&
        zone.observedSeconds<=zone.endSeconds-zone.startSeconds+0.001&&
        Finite(zone.entrySpeedKmh)&&Finite(zone.exitSpeedKmh)&&
        zone.entrySpeedKmh>=0.0&&zone.exitSpeedKmh>=0.0&&
        Finite(zone.peakInput)&&zone.peakInput>=0.0&&zone.peakInput<=1.0&&
        Finite(zone.averageInput)&&zone.averageInput>=0.0&&zone.averageInput<=1.0&&
        Finite(zone.maximumDecelerationMps2)&&zone.maximumDecelerationMps2>=0.0&&
        Finite(zone.observedDistanceMeters)&&zone.observedDistanceMeters>=0.0&&
        zone.minimumConfidence>=0.8&&zone.minimumConfidence<=1.0&&
        zone.contributingIntervals>0&&!zone.hasInterpolatedBoundaries&&
        !zone.knownOfficialBrakingZone&&!zone.changedRaceOutcome;
}

// The elapsed interval ends at the newest recorded sample. For a sustained
// brake episode, this deliberately counts only intervals whose end sample
// meets the hysteresis state; it never invents a sub-frame onset timestamp.
inline BrakeZoneReview AnalyzeBrakeZones(const Timeline& timeline,int slot,
    BrakeZoneSettings settings={},TimeRange range={},bool filter=false) noexcept {
    BrakeZoneReview out;
    if(!ValidSlot(slot)||!settings.Valid()||timeline.Size()<2||
       (filter&&!range.Valid()))return out;
    out.slot=slot;
    out.attempt=timeline.First()->attempt;
    BrakeZone active;
    bool inZone=false;
    double lastQualifiedSeconds=0.0;
    double totalInputSeconds=0.0;
    const auto finish=[&]() noexcept {
        if(!inZone)return;
        inZone=false;
        active.averageInput=active.observedSeconds>0.0?
            Clamp01(totalInputSeconds/active.observedSeconds):0.0;
        if(active.observedSeconds+TimeEpsilon<settings.minimumDuration||
           active.contributingIntervals==0){++out.skippedTooShort;return;}
        active.valid=true;
        if(!ValidBrakeZone(active)){++out.skippedTooShort;return;}
        if(out.accepted<BrakeZoneCapacity)out.zones[out.accepted++]=active;
        else {
            std::move(out.zones.begin()+1,out.zones.end(),out.zones.begin());
            out.zones.back()=active;
            ++out.dropped;
        }
        out.brakingSeconds+=active.observedSeconds;
        out.brakingDistanceMeters+=active.observedDistanceMeters;
        out.highestDecelerationMps2=std::max(out.highestDecelerationMps2,
            active.maximumDecelerationMps2);
    };
    const Frame* previous=nullptr;
    for(std::size_t i=0;i<timeline.Size();++i) {
        const Frame* now=timeline.At(i);
        if(!now||ValidateFrame(*now)!=Reject::None)return {};
        if(filter&&!range.Contains(now->activeSeconds)) {
            finish();previous=nullptr;continue;
        }
        if(previous&&ValidateTransition(*previous,*now)!=Reject::None)return {};
        if(!previous){previous=now;continue;}
        const auto& before=previous->cars[static_cast<std::size_t>(slot)];
        const auto& car=now->cars[static_cast<std::size_t>(slot)];
        const double dt=now->activeSeconds-previous->activeSeconds;
        const double speed=SpeedKmh(Length(car.velocity));
        const double oldSpeed=SpeedKmh(Length(before.velocity));
        const bool confidence=std::min(before.roadConfidence,car.roadConfidence)>=
            settings.minimumRoadConfidence;
        const bool fast=std::max(speed,oldSpeed)>=settings.minimumSpeedKmh;
        out.observedSeconds+=dt;
        if(!confidence){++out.rejectedConfidence;finish();previous=now;continue;}
        if(!fast){++out.rejectedSpeed;finish();previous=now;continue;}
        if(!inZone&&car.brake>=settings.entry) {
            active={};
            active.slot=slot;
            active.attempt=now->attempt;
            active.revision=now->revision;
            active.startSeconds=previous->activeSeconds;
            active.firstSourceFrame=previous->sourceFrame;
            active.entrySpeedKmh=oldSpeed;
            active.minimumConfidence=1.0;
            lastQualifiedSeconds=now->activeSeconds;
            totalInputSeconds=0.0;
            inZone=true;
        }
        if(inZone) {
            if(car.brake<settings.release&&
               now->activeSeconds-lastQualifiedSeconds>settings.maximumCoastSeconds) {
                finish();previous=now;continue;
            }
            if(car.brake>=settings.release)lastQualifiedSeconds=now->activeSeconds;
            active.lastSourceFrame=now->sourceFrame;
            active.endSeconds=now->activeSeconds;
            active.exitSpeedKmh=speed;
            active.observedSeconds+=dt;
            active.peakInput=std::max(active.peakInput,car.brake);
            active.minimumConfidence=std::min(active.minimumConfidence,
                std::min(before.roadConfidence,car.roadConfidence));
            active.observedDistanceMeters+=Distance(before.position,car.position)/100.0;
            active.maximumDecelerationMps2=std::max(active.maximumDecelerationMps2,
                (oldSpeed-speed)/(3.6*dt));
            totalInputSeconds+=car.brake*dt;
            ++active.contributingIntervals;
        }
        previous=now;
    }
    finish();
    out.valid=Finite(out.observedSeconds)&&out.observedSeconds>0.0&&
        Finite(out.brakingSeconds)&&Finite(out.brakingDistanceMeters)&&
        Finite(out.highestDecelerationMps2);
    return out;
}

struct BrakeZoneDifference final {
    bool valid=false;
    double averageEpisodeDurationDelta=0.0;
    double totalBrakingSecondsDelta=0.0;
    double brakingDistanceDeltaMeters=0.0;
    double maximumDecelerationDeltaMps2=0.0;
    int episodeCountDelta=0;
    bool officialPaceDifference=false;
};

inline BrakeZoneDifference CompareBrakeZoneReviews(const BrakeZoneReview& baseline,
    const BrakeZoneReview& candidate) noexcept {
    if(!baseline.valid||!candidate.valid||baseline.slot!=candidate.slot||
       baseline.accepted==0||candidate.accepted==0)return {};
    const auto mean=[](const BrakeZoneReview& review) noexcept {
        double sum=0.0;
        for(std::size_t i=0;i<review.accepted;++i)
            sum+=review.zones[i].observedSeconds;
        return sum/static_cast<double>(review.accepted);
    };
    BrakeZoneDifference result;
    result.averageEpisodeDurationDelta=mean(candidate)-mean(baseline);
    result.totalBrakingSecondsDelta=candidate.brakingSeconds-baseline.brakingSeconds;
    result.brakingDistanceDeltaMeters=candidate.brakingDistanceMeters-
        baseline.brakingDistanceMeters;
    result.maximumDecelerationDeltaMps2=candidate.highestDecelerationMps2-
        baseline.highestDecelerationMps2;
    result.episodeCountDelta=static_cast<int>(candidate.accepted)-
        static_cast<int>(baseline.accepted);
    result.valid=Finite(result.averageEpisodeDurationDelta)&&
        Finite(result.totalBrakingSecondsDelta)&&
        Finite(result.brakingDistanceDeltaMeters)&&
        Finite(result.maximumDecelerationDeltaMps2);
    return result;
}

} // namespace latebrake::studio
