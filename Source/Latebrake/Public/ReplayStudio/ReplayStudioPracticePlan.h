#pragma once
#include "ReplayStudio/ReplayStudioInsightDeck.h"
#include "ReplayStudio/ReplayStudioSessionVerifier.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace latebrake::studio {

// This is a local learning aid derived from frozen observations, never a
// challenge, penalty, ranking, or authoritative lap-time measurement.
enum class PracticeFocus : std::uint8_t {
    ReviewBrakeOnset,
    ReviewPedalOverlap,
    ReviewSteeringWithThrottle,
    ObserveTrafficSeparation,
    ObserveClosingMotion,
    ExploreReferenceLine,
    InspectSampleCoverage,
    ReviewRecordedInputs
};

inline const char* PracticeFocusTitle(PracticeFocus focus) noexcept {
    switch(focus) {
    case PracticeFocus::ReviewBrakeOnset: return "Inspect braking onset";
    case PracticeFocus::ReviewPedalOverlap: return "Compare pedal overlap";
    case PracticeFocus::ReviewSteeringWithThrottle: return "Compare steering and power";
    case PracticeFocus::ObserveTrafficSeparation: return "Inspect nearby traffic";
    case PracticeFocus::ObserveClosingMotion: return "Inspect changing separation";
    case PracticeFocus::ExploreReferenceLine: return "Inspect reference-line samples";
    case PracticeFocus::InspectSampleCoverage: return "Collect more source samples";
    case PracticeFocus::ReviewRecordedInputs: return "Review sampled controls";
    }
    return "Replay observation";
}

inline const char* PracticeFocusHint(PracticeFocus focus) noexcept {
    switch(focus) {
    case PracticeFocus::ReviewBrakeOnset:
        return "Scrub observed brake application, speed change and release; no optimal line is assumed.";
    case PracticeFocus::ReviewPedalOverlap:
        return "Inspect both recorded pedals and the nearby road conditions before interpreting overlap.";
    case PracticeFocus::ReviewSteeringWithThrottle:
        return "Review recorded steering and throttle, without changing vehicle controls.";
    case PracticeFocus::ObserveTrafficSeparation:
        return "Observe sampled car distances, without assigning blame or a passing order.";
    case PracticeFocus::ObserveClosingMotion:
        return "Compare measured separation with the approximate constant-velocity projection.";
    case PracticeFocus::ExploreReferenceLine:
        return "Browse the authored schematic circuit; it is not a checkpoint adjudicator.";
    case PracticeFocus::InspectSampleCoverage:
        return "Check capture duration, missed frames and source validity before interpreting a trend.";
    case PracticeFocus::ReviewRecordedInputs:
        return "Inspect the proportion of measured throttle, brake and steering samples.";
    }
    return "Source evidence unavailable";
}

inline constexpr std::size_t MaximumPracticeGoals=7;

struct PracticeGoal final {
    bool valid=false;
    PracticeFocus focus=PracticeFocus::InspectSampleCoverage;
    int slot=-1;
    std::uint64_t attempt=0;
    std::uint64_t evidenceFrames=0;
    std::uint64_t sourceFrame=0;
    double evidenceSeconds=0.0;
    double observedValue=0.0;
    unsigned priority=0;
    bool canInspectSource=false;
    const char* title="";
    const char* hint="";
    bool prescribesUnsafeDriving=false;
    bool officialLapVerdict=false;
    bool altersVehicleSetup=false;
    bool altersRaceRewards=false;
};

struct PracticePlan final {
    bool valid=false;
    bool qualifiedEvidence=false;
    std::uint64_t attempt=0;
    int focusSlot=-1;
    double observedSeconds=0.0;
    std::size_t count=0;
    std::array<PracticeGoal,MaximumPracticeGoals> goals{};
    bool changesProgression=false;
    bool changesRaceClock=false;
    bool controlsPawn=false;
    const PracticeGoal* At(std::size_t index) const noexcept {
        return index<count?&goals[index]:nullptr;
    }
};

struct PracticePlanSettings final {
    double minimumReliableSeconds=2.0;
    std::size_t minimumReliableFrames=40;
    double minimumPedalOverlapSeconds=0.15;
    double minimumSteeringLoadSeconds=0.20;
    double minimumTrafficNearSeconds=0.10;
    double minimumBrakingSeconds=0.10;
    double minimumConfidence=0.80;
    bool Valid() const noexcept {
        return Finite(minimumReliableSeconds)&&minimumReliableSeconds>=0.5&&
            minimumReliableSeconds<=60.0&&minimumReliableFrames>=10&&
            minimumReliableFrames<=MaximumSamples&&
            Finite(minimumPedalOverlapSeconds)&&minimumPedalOverlapSeconds>=0.0&&
            minimumPedalOverlapSeconds<=30.0&&
            Finite(minimumSteeringLoadSeconds)&&minimumSteeringLoadSeconds>=0.0&&
            minimumSteeringLoadSeconds<=30.0&&
            Finite(minimumTrafficNearSeconds)&&minimumTrafficNearSeconds>=0.0&&
            minimumTrafficNearSeconds<=30.0&&
            Finite(minimumBrakingSeconds)&&minimumBrakingSeconds>=0.0&&
            minimumBrakingSeconds<=30.0&&
            Finite(minimumConfidence)&&minimumConfidence>=0.8&&
            minimumConfidence<=1.0;
    }
};

inline bool ValidPracticeGoal(const PracticeGoal& item) noexcept {
    return item.valid&&ValidSlot(item.slot)&&item.attempt!=0&&
        item.evidenceFrames>0&&Finite(item.evidenceSeconds)&&
        item.evidenceSeconds>=0.0&&Finite(item.observedValue)&&
        item.priority>=1&&item.priority<=100&&item.title&&item.hint&&
        !item.prescribesUnsafeDriving&&!item.officialLapVerdict&&
        !item.altersVehicleSetup&&!item.altersRaceRewards;
}

// Caller must provide a sealed Session. Original source frames remain in
// Session::Frames(); this plan stores no mutable physical frame or pointer.
inline PracticePlan BuildPracticePlan(const Session& session,int focusSlot,
    PracticePlanSettings settings={}) noexcept {
    PracticePlan plan;
    if(!settings.Valid()||!ValidSlot(focusSlot)||!session.Sealed()||
       !session.Readout().valid)return plan;
    const auto& timeline=session.Frames();
    if(timeline.Size()<2)return plan;
    plan.valid=true;
    plan.attempt=session.Readout().attempt;
    plan.focusSlot=focusSlot;
    plan.observedSeconds=timeline.Last()->activeSeconds-timeline.First()->activeSeconds;
    plan.qualifiedEvidence=!session.Imported()&&
        timeline.Size()>=settings.minimumReliableFrames&&
        plan.observedSeconds>=settings.minimumReliableSeconds&&
        session.Quality().valid;
    const auto append=[&](PracticeFocus focus,unsigned priority,double duration,
        double value,std::uint64_t frames,bool inspect) noexcept {
        if(plan.count>=MaximumPracticeGoals||frames==0||
           !Finite(duration)||duration<0.0||!Finite(value))return;
        PracticeGoal goal;
        goal.valid=true;
        goal.focus=focus;
        goal.slot=focusSlot;
        goal.attempt=plan.attempt;
        goal.evidenceFrames=frames;
        goal.sourceFrame=timeline.First()->sourceFrame;
        goal.evidenceSeconds=duration;
        goal.observedValue=value;
        goal.priority=priority;
        goal.canInspectSource=inspect;
        goal.title=PracticeFocusTitle(focus);
        goal.hint=PracticeFocusHint(focus);
        if(ValidPracticeGoal(goal))plan.goals[plan.count++]=goal;
    };
    // On incomplete or imported evidence present only a review/coverage hint.
    // Never say that an imported archive has been authenticated by the game.
    if(!plan.qualifiedEvidence) {
        append(PracticeFocus::InspectSampleCoverage,90,plan.observedSeconds,
            static_cast<double>(timeline.Size()),timeline.Size(),true);
        return plan;
    }
    const auto brake=AnalyzeBrakeZones(timeline,focusSlot);
    const auto input=AnalyzeControlBalance(timeline,focusSlot);
    const auto margin=ReviewSafetyMargins(timeline);
    const auto line=AnalyzeRacingLine(timeline,focusSlot);
    if(!brake.valid||!input.valid||!margin.valid) {
        plan.qualifiedEvidence=false;
        append(PracticeFocus::InspectSampleCoverage,90,plan.observedSeconds,
            static_cast<double>(timeline.Size()),timeline.Size(),true);
        return plan;
    }
    auto overlap=input.secondsByMode[static_cast<std::size_t>(ControlMode::Simultaneous)];
    if(overlap>=settings.minimumPedalOverlapSeconds)
        append(PracticeFocus::ReviewPedalOverlap,95,overlap,
            input.Share(ControlMode::Simultaneous),input.totalSamples,true);
    const auto steering=input.secondsByMode[static_cast<std::size_t>(ControlMode::SteeringLoad)];
    if(steering>=settings.minimumSteeringLoadSeconds)
        append(PracticeFocus::ReviewSteeringWithThrottle,82,steering,
            input.Share(ControlMode::SteeringLoad),input.totalSamples,true);
    if(brake.accepted&&brake.brakingSeconds>=settings.minimumBrakingSeconds)
        append(PracticeFocus::ReviewBrakeOnset,84,brake.brakingSeconds,
            static_cast<double>(brake.accepted),timeline.Size(),true);
    const int other=focusSlot==0?1:0;
    const auto* pair=margin.Pair(focusSlot,other);
    if(pair&&pair->valid&&pair->nearSeconds>=settings.minimumTrafficNearSeconds)
        append(PracticeFocus::ObserveTrafficSeparation,75,pair->nearSeconds,
            pair->minimumObservedCm/100.0,pair->observations,true);
    if(pair&&pair->valid&&pair->potentialApproachSeconds>=settings.minimumTrafficNearSeconds)
        append(PracticeFocus::ObserveClosingMotion,72,pair->potentialApproachSeconds,
            pair->minimumProjectedCm/100.0,pair->observations,true);
    if(line.valid&&line.supportedCells>=2)
        append(PracticeFocus::ExploreReferenceLine,48,plan.observedSeconds,
            static_cast<double>(line.supportedCells),line.onReferenceRoad,true);
    append(PracticeFocus::ReviewRecordedInputs,40,plan.observedSeconds,
        input.Share(ControlMode::Throttle),input.totalSamples,true);
    std::stable_sort(plan.goals.begin(),plan.goals.begin()+
        static_cast<std::ptrdiff_t>(plan.count),
        [](const PracticeGoal& a,const PracticeGoal& b) {
            return a.priority>b.priority;
        });
    return plan;
}

inline bool ValidatePracticePlan(const PracticePlan& plan) noexcept {
    if(!plan.valid||!ValidSlot(plan.focusSlot)||plan.attempt==0||
       !Finite(plan.observedSeconds)||plan.observedSeconds<=0.0||
       plan.count==0||plan.count>MaximumPracticeGoals||
       plan.changesProgression||plan.changesRaceClock||plan.controlsPawn)return false;
    unsigned last=101;
    for(std::size_t i=0;i<plan.count;++i) {
        const auto& goal=plan.goals[i];
        if(!ValidPracticeGoal(goal)||goal.attempt!=plan.attempt||
           goal.slot!=plan.focusSlot||goal.priority>last)return false;
        last=goal.priority;
    }
    return true;
}

} // namespace latebrake::studio
