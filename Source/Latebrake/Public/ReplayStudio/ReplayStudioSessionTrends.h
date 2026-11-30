#pragma once
#include "ReplayStudio/ReplayStudioSessionVerifier.h"
#include "ReplayStudio/ReplayStudioStatistics.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

namespace latebrake::studio {

// A named selection of independent sessions, in the explicit order chosen
// by a local user. The order does NOT assert actual race chronology.
inline constexpr std::size_t MaximumTrendSessions=12;

struct TrendSettings final {
    std::size_t minimumFrames=20;
    double minimumObservedSeconds=0.75;
    double minimumRoadConfidence=0.81;
    bool includeImported=true;
    bool Valid() const noexcept {
        return minimumFrames>=2&&minimumFrames<=MaximumSamples&&
            Finite(minimumObservedSeconds)&&minimumObservedSeconds>=0.05&&
            minimumObservedSeconds<=15.0&&Finite(minimumRoadConfidence)&&
            minimumRoadConfidence>=0.8&&minimumRoadConfidence<=1.0;
    }
};

struct TrendSample final {
    bool valid=false;
    bool imported=false;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    int focus=-1;
    std::size_t recordedFrames=0;
    double sampledSeconds=0.0;
    double averageSampledSpeedKmh=0.0;
    double sampledDistanceMeters=0.0;
    double brakingFraction=0.0;
    double throttleFraction=0.0;
    double meanSteeringMagnitude=0.0;
    double minimumRoadConfidence=0.0;
    Sha256Digest fingerprint{};
    bool isOfficialPerformance=false;
    bool establishedRaceOrder=false;
};

struct TrendOmission final {
    enum class Reason : std::uint8_t {
        NullSession, Unsealed, TooShort, BadQuality, DuplicateSource,
        Unsupported, Capacity
    } reason=Reason::NullSession;
    std::size_t selectedIndex=0;
};

struct TrendAggregate final {
    bool valid=false;
    std::uint64_t observations=0;
    double mean=0.0;
    double minimum=0.0;
    double maximum=0.0;
    double standardDeviation=0.0;
};

inline TrendAggregate AggregateTrend(std::span<const double> values) noexcept {
    TrendAggregate out;
    StreamingMoments moments;
    for(double value:values)if(!moments.Push(value))return {};
    if(moments.count==0)return out;
    out.valid=true;
    out.observations=moments.count;
    out.mean=moments.mean;
    out.minimum=moments.minimum;
    out.maximum=moments.maximum;
    out.standardDeviation=moments.StdDev();
    return out;
}

struct TrendDelta final {
    bool valid=false;
    double earliest=0.0;
    double latest=0.0;
    double absoluteChange=0.0;
    double percentageChange=0.0;
    bool moreIsOfficiallyBetter=false;
    bool establishesImprovement=false;
};

inline TrendDelta CompareSelectionEndpoints(double baseline,double latest) noexcept {
    TrendDelta out;
    if(!Finite(baseline)||!Finite(latest)||baseline<0.0||latest<0.0)
        return out;
    out.valid=true;
    out.earliest=baseline;
    out.latest=latest;
    out.absoluteChange=latest-baseline;
    if(baseline>1.0e-6)
        out.percentageChange=100.0*out.absoluteChange/baseline;
    if(!Finite(out.percentageChange))return {};
    return out;
}

struct TrendReport final {
    bool valid=false;
    int focus=-1;
    std::size_t selected=0;
    std::size_t accepted=0;
    std::size_t omissions=0;
    std::size_t totalDropped=0;
    std::array<TrendSample,MaximumTrendSessions> sessions{};
    std::array<TrendOmission,MaximumTrendSessions> omitted{};
    TrendAggregate speed{};
    TrendAggregate brakingFraction{};
    TrendAggregate throttleFraction{};
    TrendAggregate steeringMagnitude{};
    TrendAggregate sampledDistance{};
    TrendDelta speedDelta{};
    TrendDelta brakingDelta{};
    TrendDelta throttleDelta{};
    TrendDelta steeringDelta{};
    bool importedDataIncluded=false;
    bool sequencesChronologicallyVerified=false;
    bool provesSessionAuthenticity=false;
    bool evaluatesOfficialLapTime=false;
    bool awardsCareerProgress=false;
    const TrendSample* At(std::size_t index) const noexcept {
        return index<accepted?&sessions[index]:nullptr;
    }
};

inline bool ValidTrendSample(const TrendSample& sample) noexcept {
    return sample.valid&&ValidSlot(sample.focus)&&sample.attempt!=0&&
        sample.revision!=0&&sample.recordedFrames>=2&&
        sample.recordedFrames<=MaximumSamples&&
        Finite(sample.sampledSeconds)&&sample.sampledSeconds>0.0&&
        Finite(sample.averageSampledSpeedKmh)&&sample.averageSampledSpeedKmh>=0.0&&
        Finite(sample.sampledDistanceMeters)&&sample.sampledDistanceMeters>=0.0&&
        Finite(sample.brakingFraction)&&sample.brakingFraction>=0.0&&
        sample.brakingFraction<=1.0&&Finite(sample.throttleFraction)&&
        sample.throttleFraction>=0.0&&sample.throttleFraction<=1.0&&
        Finite(sample.meanSteeringMagnitude)&&sample.meanSteeringMagnitude>=0.0&&
        sample.meanSteeringMagnitude<=1.0&&
        Finite(sample.minimumRoadConfidence)&&sample.minimumRoadConfidence>=0.8&&
        sample.minimumRoadConfidence<=1.0&&!sample.isOfficialPerformance&&
        !sample.establishedRaceOrder;
}

// Computation is local and bounded. A repeat fingerprint refers to identical
// serialized source content, never to an official authentication signature.
inline TrendReport AnalyzeSelectedSessions(
    std::span<const Session* const> selected,int focus,
    TrendSettings settings={}) noexcept {
    TrendReport out;
    if(!ValidSlot(focus)||!settings.Valid()||selected.empty())return out;
    out.focus=focus;
    out.selected=selected.size();
    const auto omit=[&](std::size_t index,TrendOmission::Reason reason) noexcept {
        if(out.omissions<MaximumTrendSessions)
            out.omitted[out.omissions++]={reason,index};
        else ++out.totalDropped;
    };
    std::array<double,MaximumTrendSessions> speeds{};
    std::array<double,MaximumTrendSessions> brakes{};
    std::array<double,MaximumTrendSessions> throttles{};
    std::array<double,MaximumTrendSessions> steerings{};
    std::array<double,MaximumTrendSessions> distances{};
    for(std::size_t index=0;index<selected.size();++index) {
        if(index>=MaximumTrendSessions){omit(index,TrendOmission::Reason::Capacity);continue;}
        const Session* source=selected[index];
        if(!source){omit(index,TrendOmission::Reason::NullSession);continue;}
        if(!source->Sealed()){omit(index,TrendOmission::Reason::Unsealed);continue;}
        if(source->Imported()&&!settings.includeImported) {
            omit(index,TrendOmission::Reason::Unsupported);continue;
        }
        const auto& stat=source->Statistics();
        if(!stat.valid||stat.acceptedFrames<settings.minimumFrames||
           stat.sampledSeconds<settings.minimumObservedSeconds) {
            omit(index,TrendOmission::Reason::TooShort);continue;
        }
        const auto& car=stat.cars[static_cast<std::size_t>(focus)];
        if(!car.valid||car.minimumRoadConfidence<settings.minimumRoadConfidence){
            omit(index,TrendOmission::Reason::BadQuality);continue;
        }
        const auto verification=VerifyReplaySession(*source,0.10);
        if(!verification.consistent||!verification.digest.valid) {
            omit(index,TrendOmission::Reason::BadQuality);continue;
        }
        bool duplicate=false;
        for(std::size_t previous=0;previous<out.accepted;++previous)
            if(out.sessions[previous].fingerprint==verification.digest.sha256){
                duplicate=true;break;
            }
        if(duplicate){omit(index,TrendOmission::Reason::DuplicateSource);continue;}
        TrendSample sample;
        sample.valid=true;
        sample.imported=source->Imported();
        sample.attempt=source->Readout().attempt;
        sample.revision=source->Readout().revision;
        sample.focus=focus;
        sample.recordedFrames=stat.acceptedFrames;
        sample.sampledSeconds=stat.sampledSeconds;
        sample.averageSampledSpeedKmh=car.speedKmh.mean;
        sample.sampledDistanceMeters=car.distanceMeters;
        sample.brakingFraction=car.BrakeShare();
        sample.throttleFraction=car.ThrottleShare();
        sample.meanSteeringMagnitude=car.steeringMagnitude.mean;
        sample.minimumRoadConfidence=car.minimumRoadConfidence;
        sample.fingerprint=verification.digest.sha256;
        if(!ValidTrendSample(sample)){
            omit(index,TrendOmission::Reason::BadQuality);continue;
        }
        if(out.accepted>=MaximumTrendSessions){
            omit(index,TrendOmission::Reason::Capacity);continue;
        }
        const auto cursor=out.accepted++;
        out.sessions[cursor]=sample;
        out.importedDataIncluded|=sample.imported;
        speeds[cursor]=sample.averageSampledSpeedKmh;
        brakes[cursor]=sample.brakingFraction;
        throttles[cursor]=sample.throttleFraction;
        steerings[cursor]=sample.meanSteeringMagnitude;
        distances[cursor]=sample.sampledDistanceMeters;
    }
    if(out.accepted==0)return out;
    const std::size_t used=out.accepted;
    out.speed=AggregateTrend(std::span(speeds).first(used));
    out.brakingFraction=AggregateTrend(std::span(brakes).first(used));
    out.throttleFraction=AggregateTrend(std::span(throttles).first(used));
    out.steeringMagnitude=AggregateTrend(std::span(steerings).first(used));
    out.sampledDistance=AggregateTrend(std::span(distances).first(used));
    if(used>=2) {
        out.speedDelta=CompareSelectionEndpoints(speeds[0],speeds[used-1]);
        out.brakingDelta=CompareSelectionEndpoints(brakes[0],brakes[used-1]);
        out.throttleDelta=CompareSelectionEndpoints(throttles[0],throttles[used-1]);
        out.steeringDelta=CompareSelectionEndpoints(steerings[0],steerings[used-1]);
    }
    out.valid=out.speed.valid&&out.brakingFraction.valid&&
        out.throttleFraction.valid&&out.steeringMagnitude.valid&&
        out.sampledDistance.valid;
    return out;
}

inline bool ValidateTrendReport(const TrendReport& report) noexcept {
    if(!report.valid||!ValidSlot(report.focus)||report.accepted==0||
       report.accepted>MaximumTrendSessions||report.selected<report.accepted||
       !report.speed.valid||!report.brakingFraction.valid||
       !report.throttleFraction.valid||!report.steeringMagnitude.valid||
       !report.sampledDistance.valid||report.sequencesChronologicallyVerified||
       report.provesSessionAuthenticity||report.evaluatesOfficialLapTime||
       report.awardsCareerProgress)return false;
    for(std::size_t i=0;i<report.accepted;++i)
        if(!ValidTrendSample(report.sessions[i])||
           report.sessions[i].focus!=report.focus)return false;
    if(report.accepted>=2&&(!report.speedDelta.valid||
        !report.brakingDelta.valid||!report.throttleDelta.valid||
        !report.steeringDelta.valid))return false;
    return true;
}

} // namespace latebrake::studio
