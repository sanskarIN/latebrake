#pragma once
#include "ReplayStudio/ReplayStudioTraffic.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

inline constexpr std::size_t MaximumTrafficEpisodes=128;

struct EpisodeSettings final {
    double enterDistanceCm=1100.0;
    double leaveDistanceCm=1500.0;
    double minimumSeconds=0.1;
    double maximumSeconds=120.0;
    bool authorizeOvertakingVerdict=false;
};

inline bool ValidEpisodeSettings(EpisodeSettings settings) noexcept {
    return Finite(settings.enterDistanceCm)&&settings.enterDistanceCm>=200.0&&
        settings.enterDistanceCm<=3000.0&&
        Finite(settings.leaveDistanceCm)&&
        settings.leaveDistanceCm>=settings.enterDistanceCm+100.0&&
        settings.leaveDistanceCm<=4000.0&&
        Finite(settings.minimumSeconds)&&settings.minimumSeconds>=0.05&&
        settings.minimumSeconds<=5.0&&
        Finite(settings.maximumSeconds)&&settings.maximumSeconds>=settings.minimumSeconds&&
        settings.maximumSeconds<=120.0&&
        !settings.authorizeOvertakingVerdict;
}

struct TrafficEpisode final {
    bool valid=false;
    int first=-1;
    int second=-1;
    std::uint64_t startFrame=0;
    std::uint64_t endFrame=0;
    TimeRange interval{};
    double minimumGapCm=0.0;
    double maximumClosingCmps=0.0;
    double averageGapCm=0.0;
    std::uint64_t observations=0;
    std::uint64_t sideBySideObservations=0;
    bool apparentOrderingSwapped=false;
    bool officialOvertake=false;
    bool collisionConfirmed=false;
};

struct EpisodeCollection final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::array<TrafficEpisode,MaximumTrafficEpisodes> episodes{};
    std::size_t count=0;
    std::uint64_t ignoredShort=0;
    std::uint64_t droppedForCapacity=0;
    bool officialRaceTelemetry=false;
    const TrafficEpisode* At(std::size_t index) const noexcept {
        return index<count?&episodes[index]:nullptr;
    }
};

struct ActiveEpisode final {
    bool active=false;
    int first=-1;
    int second=-1;
    std::uint64_t startFrame=0;
    std::uint64_t endFrame=0;
    double startSeconds=0.0;
    double endSeconds=0.0;
    double minimumGapCm=std::numeric_limits<double>::infinity();
    double maximumClosingCmps=0.0;
    double summedGapCm=0.0;
    std::uint64_t observations=0;
    std::uint64_t sideBySideObservations=0;
    double initialAlongCm=0.0;
    double latestAlongCm=0.0;
};

inline EpisodeCollection AnalyzeTrafficEpisodes(const Timeline& timeline,
    EpisodeSettings policy={}) noexcept {
    EpisodeCollection result;
    if(!timeline.HasPlayback()||!ValidEpisodeSettings(policy))return result;
    result.valid=true;
    result.attempt=timeline.First()->attempt;
    std::array<ActiveEpisode,PairCount> active{};
    const auto finish=[&](ActiveEpisode& source) {
        if(!source.active)return;
        const double duration=source.endSeconds-source.startSeconds;
        if(duration<policy.minimumSeconds || source.observations<2) {
            ++result.ignoredShort;
            source={};
            return;
        }
        if(result.count>=MaximumTrafficEpisodes) {
            ++result.droppedForCapacity;
            source={};
            return;
        }
        TrafficEpisode episode;
        episode.valid=true;
        episode.first=source.first;
        episode.second=source.second;
        episode.startFrame=source.startFrame;
        episode.endFrame=source.endFrame;
        episode.interval={source.startSeconds,source.endSeconds};
        episode.minimumGapCm=source.minimumGapCm;
        episode.maximumClosingCmps=source.maximumClosingCmps;
        episode.averageGapCm=source.summedGapCm/source.observations;
        episode.observations=source.observations;
        episode.sideBySideObservations=source.sideBySideObservations;
        episode.apparentOrderingSwapped=
            source.initialAlongCm*source.latestAlongCm<0.0;
        if(episode.interval.Valid()&&Finite(episode.averageGapCm))
            result.episodes[result.count++]=episode;
        else ++result.ignoredShort;
        source={};
    };
    for(std::size_t i=0;i<timeline.Size();++i) {
        const Frame* frame=timeline.At(i);
        if(!frame||ValidateFrame(*frame)!=Reject::None) return {};
        Observation view;
        view.valid=true;
        view.attempt=frame->attempt;
        view.revision=frame->revision;
        view.seconds=frame->activeSeconds;
        view.lowerFrame=frame->sourceFrame;
        view.upperFrame=frame->sourceFrame;
        view.cars=frame->cars;
        if(!ValidObservation(view))return {};
        std::size_t pair=0;
        for(int first=0;first<static_cast<int>(CarCount);++first) {
            for(int second=first+1;second<static_cast<int>(CarCount);++second) {
                auto observed=ObservePair(view,first,second);
                if(!observed.valid)return {};
                auto& episode=active[pair++];
                if(episode.active &&
                   (observed.gapCm>policy.leaveDistanceCm ||
                    frame->activeSeconds-episode.startSeconds>policy.maximumSeconds)) {
                    finish(episode);
                }
                if(!episode.active&&observed.gapCm<=policy.enterDistanceCm) {
                    episode={};
                    episode.active=true;
                    episode.first=first;
                    episode.second=second;
                    episode.startFrame=frame->sourceFrame;
                    episode.startSeconds=frame->activeSeconds;
                    episode.initialAlongCm=observed.longitudinalGapCm;
                }
                if(episode.active) {
                    episode.endFrame=frame->sourceFrame;
                    episode.endSeconds=frame->activeSeconds;
                    episode.minimumGapCm=std::min(episode.minimumGapCm,
                        observed.gapCm);
                    episode.maximumClosingCmps=std::max(episode.maximumClosingCmps,
                        observed.closingCmps);
                    episode.summedGapCm+=observed.gapCm;
                    ++episode.observations;
                    if(observed.sideBySide)++episode.sideBySideObservations;
                    episode.latestAlongCm=observed.longitudinalGapCm;
                }
            }
        }
    }
    for(auto& episode:active)finish(episode);
    std::stable_sort(result.episodes.begin(),result.episodes.begin()+result.count,
        [](const TrafficEpisode& a,const TrafficEpisode& b) {
            if(a.interval.start!=b.interval.start)
                return a.interval.start<b.interval.start;
            if(a.first!=b.first)return a.first<b.first;
            return a.second<b.second;
        });
    return result;
}

struct EpisodeFocusReview final {
    bool valid=false;
    int slot=-1;
    std::uint64_t episodes=0;
    double cumulativeSeconds=0.0;
    double closestObservedMeters=0.0;
    std::uint64_t apparentSwapEpisodes=0;
    std::uint64_t sideBySideEpisodes=0;
    bool officialPassingUnknown=true;
};

inline EpisodeFocusReview ReviewTrafficEpisodes(const EpisodeCollection& episodes,
    int slot) noexcept {
    EpisodeFocusReview result;
    if(!episodes.valid||!ValidSlot(slot))return result;
    result.slot=slot;
    double closest=std::numeric_limits<double>::infinity();
    for(std::size_t i=0;i<episodes.count;++i) {
        const auto& episode=episodes.episodes[i];
        if(!episode.valid || (episode.first!=slot&&episode.second!=slot))continue;
        ++result.episodes;
        result.cumulativeSeconds+=episode.interval.Duration();
        closest=std::min(closest,episode.minimumGapCm);
        if(episode.apparentOrderingSwapped)++result.apparentSwapEpisodes;
        if(episode.sideBySideObservations>0)++result.sideBySideEpisodes;
    }
    result.closestObservedMeters=
        result.episodes>0?closest/100.0:0.0;
    result.valid=true;
    return result;
}

} // namespace latebrake::studio
