#pragma once
#include "ReplayStudio/ReplayStudioTimeline.h"
#include "ReplayStudio/ReplayStudioStatistics.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace latebrake::studio {

// A time-weighted compact replay overview. Every measurement belongs to a
// recorded interval and never interpolates an unobserved vehicle trajectory.
inline constexpr std::size_t RibbonMaximumBins=96;
struct RibbonSettings final {
    double binSeconds=0.5;
    double minimumRoadConfidence=0.8;
    std::size_t minimumIntervals=1;
    bool Valid() const noexcept {
        return Finite(binSeconds)&&binSeconds>=0.05&&binSeconds<=5.0&&
            Finite(minimumRoadConfidence)&&minimumRoadConfidence>=0.8&&
            minimumRoadConfidence<=1.0&&minimumIntervals>0&&
            minimumIntervals<=MaximumSamples;
    }
};
struct RibbonCarBin final {
    bool valid=false;
    int slot=-1;
    std::uint64_t intervals=0;
    double observedSeconds=0.0;
    double meanSpeedKmh=0.0;
    double meanThrottle=0.0;
    double meanBrake=0.0;
    double meanSteering=0.0;
    double displacementMeters=0.0;
    double brakingSeconds=0.0;
    double minimumConfidence=1.0;
    bool officialLapTiming=false;
};
struct RibbonBin final {
    bool valid=false;
    double startSeconds=0.0;
    double endSeconds=0.0;
    double observationSeconds=0.0;
    std::uint64_t firstSourceFrame=0;
    std::uint64_t lastSourceFrame=0;
    std::array<RibbonCarBin,CarCount> cars{};
    std::uint64_t contributingIntervals=0;
    bool allSixSameWindow=false;
    bool claimsRacePlacement=false;
};
struct RibbonReport final {
    RibbonReport():intervals(RibbonMaximumBins){}
    bool valid=false;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    double firstSeconds=0.0;
    double lastSeconds=0.0;
    double configuredBinSeconds=0.0;
    std::size_t bins=0;
    std::size_t omittedBins=0;
    std::size_t skippedIntervals=0;
    std::size_t qualifiedBins=0;
    std::vector<RibbonBin> intervals;
    bool readOnly=true;
    bool givesTimePenalties=false;
    bool modifiesLiveRace=false;
    const RibbonBin* At(std::size_t index) const noexcept {
        return index<bins?&intervals[index]:nullptr;
    }
};

// Accumulator deltas are source-owned: a bucket receives the interval ending
// at its contained sample. No partial-frame interpolation is introduced.
inline RibbonReport BuildTelemetryRibbon(const Timeline& timeline,
    RibbonSettings settings={}) noexcept {
    RibbonReport out;
    if(!timeline.HasPlayback()||!settings.Valid())return out;
    out.attempt=timeline.First()->attempt;
    out.revision=timeline.First()->revision;
    out.firstSeconds=timeline.First()->activeSeconds;
    out.lastSeconds=timeline.Last()->activeSeconds;
    out.configuredBinSeconds=settings.binSeconds;
    const double span=out.lastSeconds-out.firstSeconds;
    if(!Finite(span)||span<=0.0)return out;
    const double required=std::floor(span/settings.binSeconds)+1.0;
    if(!Finite(required)||required>static_cast<double>(RibbonMaximumBins))return out;
    out.bins=static_cast<std::size_t>(required);
    for(std::size_t i=0;i<out.bins;++i){
        auto& bin=out.intervals[i];
        bin.startSeconds=out.firstSeconds+static_cast<double>(i)*settings.binSeconds;
        bin.endSeconds=std::min(out.lastSeconds,
            bin.startSeconds+settings.binSeconds);
        // Last exact boundary belongs to the final bucket.
        if(i+1==out.bins&&bin.endSeconds<=bin.startSeconds)
            bin.endSeconds=bin.startSeconds;
        for(std::size_t slot=0;slot<CarCount;++slot)
            bin.cars[slot].slot=static_cast<int>(slot);
    }
    for(std::size_t i=1;i<timeline.Size();++i) {
        const Frame& earlier=*timeline.At(i-1);
        const Frame& current=*timeline.At(i);
        if(ValidateFrame(current)!=Reject::None||
           ValidateTransition(earlier,current)!=Reject::None)return {};
        const double dt=current.activeSeconds-earlier.activeSeconds;
        if(!Finite(dt)||dt<=TimeEpsilon)return {};
        const double relative=(current.activeSeconds-out.firstSeconds)/settings.binSeconds;
        if(!Finite(relative)||relative<0.0)return {};
        std::size_t bucket=std::min(out.bins-1,
            static_cast<std::size_t>(relative));
        // Floating-point steps may fall a few ulps after their ideal boundary.
        if(bucket>0&&current.activeSeconds<out.intervals[bucket].startSeconds-1e-7)
            --bucket;
        auto& bin=out.intervals[bucket];
        if(bin.firstSourceFrame==0)bin.firstSourceFrame=earlier.sourceFrame;
        bin.lastSourceFrame=current.sourceFrame;
        bool confidence=true;
        for(std::size_t slot=0;slot<CarCount;++slot) {
            const auto& a=earlier.cars[slot];
            const auto& b=current.cars[slot];
            confidence&=std::min(a.roadConfidence,b.roadConfidence)>=
                settings.minimumRoadConfidence;
        }
        if(!confidence){++out.skippedIntervals;continue;}
        bin.observationSeconds+=dt;
        ++bin.contributingIntervals;
        for(std::size_t slot=0;slot<CarCount;++slot){
            const auto& a=earlier.cars[slot];
            const auto& b=current.cars[slot];
            auto& row=bin.cars[slot];
            row.observedSeconds+=dt;
            ++row.intervals;
            row.meanSpeedKmh+=SpeedKmh(Length(b.velocity))*dt;
            row.meanThrottle+=b.throttle*dt;
            row.meanBrake+=b.brake*dt;
            row.meanSteering+=b.steering*dt;
            row.displacementMeters+=Distance(a.position,b.position)/100.0;
            row.minimumConfidence=std::min(row.minimumConfidence,
                std::min(a.roadConfidence,b.roadConfidence));
            if(b.brake>=0.25)row.brakingSeconds+=dt;
        }
    }
    for(auto& bin:out.intervals){
        if(bin.contributingIntervals==0)continue;
        bin.valid=bin.contributingIntervals>=settings.minimumIntervals;
        bin.allSixSameWindow=true;
        for(auto& row:bin.cars){
            if(row.intervals!=bin.contributingIntervals||row.observedSeconds<=0.0)
                return {};
            row.meanSpeedKmh/=row.observedSeconds;
            row.meanThrottle/=row.observedSeconds;
            row.meanBrake/=row.observedSeconds;
            row.meanSteering/=row.observedSeconds;
            row.valid=bin.valid&&Finite(row.meanSpeedKmh)&&
                Finite(row.meanThrottle)&&Finite(row.meanBrake)&&
                Finite(row.meanSteering)&&Finite(row.displacementMeters)&&
                row.meanSpeedKmh>=0.0&&row.meanThrottle>=0.0&&
                row.meanThrottle<=1.0&&row.meanBrake>=0.0&&
                row.meanBrake<=1.0&&std::abs(row.meanSteering)<=1.0;
            if(!row.valid&&bin.valid)return {};
        }
        if(bin.valid)++out.qualifiedBins;
    }
    out.valid=true;
    return out;
}

inline bool ValidateTelemetryRibbon(const RibbonReport& report) noexcept {
    if(!report.valid||report.attempt==0||report.revision==0||
       report.bins==0||report.bins>RibbonMaximumBins||
       !Finite(report.firstSeconds)||!Finite(report.lastSeconds)||
       report.firstSeconds<=0.0||report.lastSeconds<=report.firstSeconds||
       !Finite(report.configuredBinSeconds)||report.configuredBinSeconds<=0.0||
       report.qualifiedBins>report.bins||!report.readOnly||
       report.givesTimePenalties||report.modifiesLiveRace)return false;
    std::size_t qualified=0;
    for(std::size_t i=0;i<report.bins;++i){
        const auto& bin=report.intervals[i];
        if(bin.claimsRacePlacement||!Finite(bin.startSeconds)||
           !Finite(bin.endSeconds)||bin.startSeconds>bin.endSeconds||
           bin.observationSeconds<0.0)return false;
        if(!bin.valid)continue;
        ++qualified;
        if(bin.contributingIntervals==0||!bin.allSixSameWindow||
           bin.firstSourceFrame==0||bin.lastSourceFrame<=bin.firstSourceFrame)
            return false;
        for(std::size_t slot=0;slot<CarCount;++slot){
            const auto& row=bin.cars[slot];
            if(!row.valid||row.slot!=static_cast<int>(slot)||
               row.intervals!=bin.contributingIntervals||
               !Finite(row.meanSpeedKmh)||row.meanSpeedKmh<0.0||
               !Finite(row.brakingSeconds)||row.brakingSeconds<0.0||
               row.brakingSeconds>row.observedSeconds+1e-6||
               row.officialLapTiming)return false;
        }
    }
    return qualified==report.qualifiedBins;
}

} // namespace latebrake::studio
