#pragma once
#include "ReplayStudio/ReplayStudioBrakeZones.h"
#include "ReplayStudio/ReplayStudioControlBalance.h"
#include "ReplayStudio/ReplayStudioRacingLine.h"
#include "ReplayStudio/ReplayStudioSafetyMargins.h"
#include "ReplayStudio/ReplayStudioQuantiles.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::studio {

enum class InsightKind : std::uint8_t {
    ConsistentObservations, HeavyBraking, SteeringLoad,
    OverlappingPedals, NearbyTraffic, FastClosingTraffic,
    TrackReferenceCoverage, EvidenceInsufficient,
    MixedDrivingInputs, NoEvidence
};

inline const char* InsightTitle(InsightKind kind) noexcept {
    switch(kind) {
    case InsightKind::ConsistentObservations:return "Sampled drive overview";
    case InsightKind::HeavyBraking:return "Observed braking episodes";
    case InsightKind::SteeringLoad:return "High steering with throttle";
    case InsightKind::OverlappingPedals:return "Overlapping throttle and brake";
    case InsightKind::NearbyTraffic:return "Nearby observed traffic";
    case InsightKind::FastClosingTraffic:return "Projected closing approach";
    case InsightKind::TrackReferenceCoverage:return "Reference line coverage";
    case InsightKind::EvidenceInsufficient:return "Limited replay evidence";
    case InsightKind::MixedDrivingInputs:return "Input mix reviewed";
    case InsightKind::NoEvidence:return "No eligible observations";
    }
    return "Unavailable";
}

inline const char* InsightDetail(InsightKind kind) noexcept {
    switch(kind) {
    case InsightKind::ConsistentObservations:
        return "Speed and input values come from accepted six-car samples.";
    case InsightKind::HeavyBraking:
        return "Compare the start and duration of sampled braking episodes.";
    case InsightKind::SteeringLoad:
        return "Inspect steering and throttle together in the replay.";
    case InsightKind::OverlappingPedals:
        return "Review simultaneous recorded pedal inputs, not a penalty.";
    case InsightKind::NearbyTraffic:
        return "Look at actual vehicle separation, not official race order.";
    case InsightKind::FastClosingTraffic:
        return "Constant-velocity projection is not a collision prediction.";
    case InsightKind::TrackReferenceCoverage:
        return "The authored track reference is schematic, not gate evidence.";
    case InsightKind::EvidenceInsufficient:
        return "A brief sample window cannot support broader conclusions.";
    case InsightKind::MixedDrivingInputs:
        return "Pedal and steering totals describe observed commands only.";
    case InsightKind::NoEvidence:
        return "No valid frozen six-car source window was available.";
    }
    return "No analysis available.";
}

struct Insight final {
    bool valid=false;
    InsightKind kind=InsightKind::NoEvidence;
    int slot=-1;
    std::uint64_t attempt=0;
    unsigned priority=0;
    double evidenceSeconds=0.0;
    double observedValue=0.0;
    std::uint64_t evidenceSamples=0;
    const char* title="";
    const char* detail="";
    bool actionableForReplay=true;
    bool givesPenalty=false;
    bool changesCareer=false;
    bool officialPerformanceClaim=false;
};

inline constexpr std::size_t MaximumInsights=10;
struct InsightDeck final {
    bool valid=false;
    std::uint64_t attempt=0;
    int focus=0;
    std::size_t count=0;
    std::array<Insight,MaximumInsights> cards{};
    bool advisoryOnly=true;
    bool controlsGameplay=false;
    const Insight* At(std::size_t index) const noexcept {
        return index<count?&cards[index]:nullptr;
    }
};

inline bool ValidInsight(const Insight& item) noexcept {
    return item.valid&&ValidSlot(item.slot)&&item.attempt!=0&&
        item.priority<=100&&Finite(item.evidenceSeconds)&&
        item.evidenceSeconds>=0&&Finite(item.observedValue)&&
        item.evidenceSamples>0&&item.title&&item.detail&&
        !item.givesPenalty&&!item.changesCareer&&
        !item.officialPerformanceClaim;
}

inline InsightDeck MakeInsightDeck(const Timeline& timeline,int slot) noexcept {
    InsightDeck out;
    if(!ValidSlot(slot)||timeline.Size()<2)return out;
    out.focus=slot;
    out.attempt=timeline.First()->attempt;
    const auto inputs=AnalyzeControlBalance(timeline,slot);
    const auto brakes=AnalyzeBrakeZones(timeline,slot);
    const auto line=AnalyzeRacingLine(timeline,slot);
    const auto margins=ReviewSafetyMargins(timeline);
    const auto speeds=SummarizeQuantiles(timeline,slot,QuantileChannel::SpeedKmh);
    if(!inputs.valid||!brakes.valid||!margins.valid||!speeds.valid)return out;
    const auto append=[&](InsightKind kind,unsigned priority,double seconds,
        double value,std::uint64_t samples) noexcept {
        if(out.count>=MaximumInsights||samples==0||!Finite(value)||
           !Finite(seconds)||seconds<0.0)return;
        Insight item;
        item.valid=true;
        item.kind=kind;
        item.slot=slot;
        item.attempt=out.attempt;
        item.priority=priority;
        item.evidenceSeconds=seconds;
        item.observedValue=value;
        item.evidenceSamples=samples;
        item.title=InsightTitle(kind);
        item.detail=InsightDetail(kind);
        if(ValidInsight(item))out.cards[out.count++]=item;
    };
    const double coverage=timeline.Last()->activeSeconds-
        timeline.First()->activeSeconds;
    append(InsightKind::ConsistentObservations,50,coverage,
        speeds.median,timeline.Size());
    const double overlap=inputs.secondsByMode[
        static_cast<std::size_t>(ControlMode::Simultaneous)];
    if(overlap>=0.15)
        append(InsightKind::OverlappingPedals,90,overlap,
            inputs.Share(ControlMode::Simultaneous),timeline.Size());
    const double load=inputs.secondsByMode[
        static_cast<std::size_t>(ControlMode::SteeringLoad)];
    if(load>=0.20)
        append(InsightKind::SteeringLoad,68,load,
            inputs.Share(ControlMode::SteeringLoad),timeline.Size());
    if(brakes.accepted>=1)
        append(InsightKind::HeavyBraking,65,brakes.brakingSeconds,
            static_cast<double>(brakes.accepted),timeline.Size());
    const auto* focus=margins.Pair(slot,slot==0?1:0);
    if(focus&&focus->valid) {
        if(focus->nearSeconds>=0.10)
            append(InsightKind::NearbyTraffic,72,focus->nearSeconds,
                focus->minimumObservedCm/100.0,focus->observations);
        if(focus->potentialApproachSeconds>=0.10)
            append(InsightKind::FastClosingTraffic,70,
                focus->potentialApproachSeconds,
                focus->maximumMeasuredClosingCmps/100.0,focus->observations);
    }
    if(line.valid&&line.supportedCells>=2)
        append(InsightKind::TrackReferenceCoverage,45,coverage,
            static_cast<double>(line.supportedCells),line.onReferenceRoad);
    if(coverage<2.0||timeline.Size()<40)
        append(InsightKind::EvidenceInsufficient,80,coverage,
            static_cast<double>(timeline.Size()),timeline.Size());
    else append(InsightKind::MixedDrivingInputs,35,coverage,
        inputs.Share(ControlMode::Braking),inputs.totalSamples);
    // Stable, deterministic priority order. This makes the most relevant
    // replay evidence visible before lower-confidence background cards.
    std::stable_sort(out.cards.begin(),out.cards.begin()+
        static_cast<std::ptrdiff_t>(out.count),
        [](const Insight& a,const Insight& b){return a.priority>b.priority;});
    out.valid=out.count>0;
    return out;
}

struct InsightNavigation final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::size_t selected=0;
    std::uint64_t lastSequence=0;
    bool localFocus=false;
    bool resultsVisible=false;
};

inline bool NavigateInsights(InsightNavigation& navigation,
    const InsightDeck& deck,int direction,
    std::uint64_t sequence,bool localFocus,bool resultsVisible) noexcept {
    if(!deck.valid||deck.count==0||!localFocus||!resultsVisible||
       sequence==0||sequence<=navigation.lastSequence||
       (direction!=1&&direction!=-1))return false;
    if(navigation.valid&&navigation.attempt!=deck.attempt)return false;
    const std::size_t previous=navigation.valid?navigation.selected:0;
    const auto count=static_cast<int>(deck.count);
    const int next=(static_cast<int>(previous)+direction+count)%count;
    navigation.valid=true;
    navigation.attempt=deck.attempt;
    navigation.selected=static_cast<std::size_t>(next);
    navigation.lastSequence=sequence;
    navigation.localFocus=localFocus;
    navigation.resultsVisible=resultsVisible;
    return true;
}

} // namespace latebrake::studio
