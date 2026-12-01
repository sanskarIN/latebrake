#pragma once
#include "ReplayStudio/ReplayStudioTraffic.h"
#include "ReplayStudio/ReplayStudioEpisodes.h"
#include "ReplayStudio/ReplayStudioStatistics.h"
#include "ReplayStudio/ReplayStudioFrameAudit.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

// An evidence-linked positional debrief. There is deliberately no
// place/finish/overtake/collision verdict: two bodies near one another
// do not establish which was in the lead at an official checkpoint.
inline constexpr std::size_t DebriefWindows=16;
inline constexpr std::size_t DebriefRivals=CarCount-1;

enum class RivalObservationKind : std::uint8_t {
    NoEvidence, ClearOfTraffic, Approaching, Receding,
    ObservedClose, ObservedParallel, ObservedSeparation
};

struct RivalInstant final {
    bool valid=false;
    int focus=-1;
    int rival=-1;
    std::uint64_t focusActor=0;
    std::uint64_t rivalActor=0;
    double seconds=0.0;
    double gapMeters=0.0;
    double alongMeters=0.0;
    double lateralMeters=0.0;
    double closingKmh=0.0;
    double focusKmh=0.0;
    double rivalKmh=0.0;
    double focusBrake=0.0;
    double rivalBrake=0.0;
    RivalObservationKind kind=RivalObservationKind::NoEvidence;
    bool hasOfficialPass=false;
    bool causedCollision=false;
};

inline RivalInstant ObserveRival(const Observation& observation,
    int focus,int rival) noexcept {
    RivalInstant out;
    if(!ValidObservation(observation)||!ValidSlot(focus)||
       !ValidSlot(rival)||focus==rival)return out;
    // ObservePair uses the first car's forward reference. Recompute the
    // focus-oriented description without rotating cached pair data.
    const auto& a=observation.cars[static_cast<std::size_t>(focus)];
    const auto& b=observation.cars[static_cast<std::size_t>(rival)];
    const Point relative=b.position-a.position;
    const Point forward{std::cos(a.headingRadians),
                        std::sin(a.headingRadians),0.0};
    const Point right{-forward.y,forward.x,0.0};
    const double gap=Length(relative);
    const double closing=gap>1.0e-8?
        -Dot(relative,b.velocity-a.velocity)/gap:0.0;
    const double along=Dot(relative,forward);
    const double lateral=Dot(relative,right);
    if(!Finite(gap)||!Finite(closing)||!Finite(along)||!Finite(lateral))
        return out;
    out.valid=true;
    out.focus=focus;
    out.rival=rival;
    out.focusActor=a.actor;
    out.rivalActor=b.actor;
    out.seconds=observation.seconds;
    out.gapMeters=gap/100.0;
    out.alongMeters=along/100.0;
    out.lateralMeters=lateral/100.0;
    out.closingKmh=SpeedKmh(closing);
    out.focusKmh=SpeedKmh(Length(a.velocity));
    out.rivalKmh=SpeedKmh(Length(b.velocity));
    out.focusBrake=a.brake;
    out.rivalBrake=b.brake;
    if(gap<=SideBySideDistanceCm &&
       std::abs(along)<=500.0 && std::abs(lateral)<=750.0)
        out.kind=RivalObservationKind::ObservedParallel;
    else if(gap<=CloseTrafficDistanceCm)
        out.kind=RivalObservationKind::ObservedClose;
    else if(closing>=TrafficMinimumRelativeSpeedCmps)
        out.kind=RivalObservationKind::Approaching;
    else if(closing<=-TrafficMinimumRelativeSpeedCmps)
        out.kind=RivalObservationKind::Receding;
    else out.kind=RivalObservationKind::ClearOfTraffic;
    return out;
}

struct RivalWindow final {
    bool valid=false;
    double firstSeconds=0.0;
    double lastSeconds=0.0;
    double minimumMeters=std::numeric_limits<double>::infinity();
    double meanMeters=0.0;
    double maximumClosingKmh=0.0;
    double timeClose=0.0;
    double timeParallel=0.0;
    double timeBrakingTogether=0.0;
    std::uint64_t observations=0;
    bool hasAuthoritativeRanking=false;
};

struct RivalDebrief final {
    bool valid=false;
    int focus=-1;
    int rival=-1;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::uint64_t samples=0;
    double firstSeconds=0.0;
    double lastSeconds=0.0;
    double nearestMeters=std::numeric_limits<double>::infinity();
    double nearestAtSeconds=0.0;
    double meanGapMeters=0.0;
    double maximumClosingKmh=0.0;
    double timeNearby=0.0;
    double timeSideBySide=0.0;
    double timeBrakingTogether=0.0;
    std::array<RivalWindow,DebriefWindows> windows{};
    std::size_t windowsUsed=0;
    std::uint64_t sequenceGaps=0;
    bool grantsCredit=false;
    bool decidesOvertake=false;
};

inline RivalDebrief SummarizeRival(const Timeline& timeline,
    int focus,int rival,TimeRange range={},bool restricted=false) noexcept {
    RivalDebrief out;
    if(!timeline.HasPlayback()||!ValidSlot(focus)||
       !ValidSlot(rival)||focus==rival||
       (restricted&&!range.Valid()))return out;
    if(!restricted)range=timeline.Range();
    const auto overlap=Intersect(range,timeline.Range());
    if(!overlap)return out;
    out.focus=focus;
    out.rival=rival;
    out.attempt=timeline.First()->attempt;
    out.revision=timeline.First()->revision;
    const double duration=overlap->Duration();
    if(duration<=TimeEpsilon)return out;
    const double cellWidth=duration/static_cast<double>(DebriefWindows);
    double sumGap=0.0;
    const Frame* preceding=nullptr;
    for(std::size_t i=0;i<timeline.Size();++i) {
        const Frame* frame=timeline.At(i);
        if(!frame||frame->activeSeconds<overlap->start||
           frame->activeSeconds>overlap->end)continue;
        const Observation observation=timeline.Evaluate(frame->activeSeconds);
        const auto instant=ObserveRival(observation,focus,rival);
        if(!instant.valid)return {};
        if(out.samples==0)out.firstSeconds=instant.seconds;
        out.lastSeconds=instant.seconds;
        ++out.samples;
        sumGap+=instant.gapMeters;
        if(instant.gapMeters<out.nearestMeters) {
            out.nearestMeters=instant.gapMeters;
            out.nearestAtSeconds=instant.seconds;
        }
        out.maximumClosingKmh=std::max(out.maximumClosingKmh,
            instant.closingKmh);
        const std::size_t w=std::min(DebriefWindows-1,
            static_cast<std::size_t>((instant.seconds-overlap->start)/cellWidth));
        auto& cell=out.windows[w];
        if(!cell.valid) {
            cell.valid=true;
            cell.firstSeconds=instant.seconds;
        }
        cell.lastSeconds=instant.seconds;
        cell.minimumMeters=std::min(cell.minimumMeters,instant.gapMeters);
        cell.maximumClosingKmh=std::max(cell.maximumClosingKmh,
            instant.closingKmh);
        cell.meanMeters+=instant.gapMeters;
        ++cell.observations;
        out.windowsUsed=std::max(out.windowsUsed,w+1);
        if(preceding) {
            const double dt=frame->activeSeconds-preceding->activeSeconds;
            if(frame->sourceFrame>preceding->sourceFrame+1)
                out.sequenceGaps+=frame->sourceFrame-preceding->sourceFrame-1;
            const bool close=instant.gapMeters*100.0<=CloseTrafficDistanceCm;
            const bool parallel=instant.kind==RivalObservationKind::ObservedParallel;
            const bool braking=instant.focusBrake>=0.25 && instant.rivalBrake>=0.25;
            if(close) {out.timeNearby+=dt;cell.timeClose+=dt;}
            if(parallel) {out.timeSideBySide+=dt;cell.timeParallel+=dt;}
            if(close&&braking){out.timeBrakingTogether+=dt;cell.timeBrakingTogether+=dt;}
        }
        preceding=frame;
    }
    for(auto& cell:out.windows)
        if(cell.valid && cell.observations>0)
            cell.meanMeters/=static_cast<double>(cell.observations);
    out.valid=out.samples>=2&&out.lastSeconds>out.firstSeconds&&
        Finite(sumGap)&&Finite(out.nearestMeters);
    if(out.valid)out.meanGapMeters=sumGap/static_cast<double>(out.samples);
    return out;
}

struct SixCarDebrief final {
    bool valid=false;
    int focus=-1;
    std::array<RivalDebrief,DebriefRivals> rivals{};
    int nearestRival=-1;
    double smallestObservedGapMeters=std::numeric_limits<double>::infinity();
    double sampledNearbySeconds=0.0;
    std::uint64_t observations=0;
    bool officialFinishPositionAvailable=false;
};

inline SixCarDebrief DebriefFleet(const Timeline& timeline,
    int focus,TimeRange range={},bool restricted=false) noexcept {
    SixCarDebrief out;
    if(!ValidSlot(focus)||!timeline.HasPlayback())return out;
    out.focus=focus;
    std::size_t used=0;
    for(int rival=0;rival<static_cast<int>(CarCount);++rival) {
        if(rival==focus)continue;
        auto review=SummarizeRival(timeline,focus,rival,range,restricted);
        if(!review.valid)return {};
        out.sampledNearbySeconds+=review.timeNearby;
        out.observations+=review.samples;
        if(review.nearestMeters<out.smallestObservedGapMeters) {
            out.smallestObservedGapMeters=review.nearestMeters;
            out.nearestRival=rival;
        }
        out.rivals[used++]=review;
    }
    out.valid=used==DebriefRivals&&out.nearestRival>=0;
    return out;
}

} // namespace latebrake::studio
