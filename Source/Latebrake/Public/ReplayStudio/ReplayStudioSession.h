#pragma once
#include "ReplayStudio/ReplayStudioArchive.h"
#include "ReplayStudio/ReplayStudioClips.h"
#include "ReplayStudio/ReplayStudioEvents.h"
#include "ReplayStudio/ReplayStudioHeatmap.h"
#include "ReplayStudio/ReplayStudioQuality.h"
#include "ReplayStudio/ReplayStudioSearch.h"
#include "ReplayStudio/ReplayStudioAnnotations.h"
#include "ReplayStudio/ReplayStudioCamera.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

struct SessionReadout final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::uint64_t acceptedFrames=0;
    double firstSeconds=0.0;
    double lastSeconds=0.0;
    QualityGrade quality=QualityGrade::NoEvidence;
    std::uint64_t eventCount=0;
    std::uint64_t sourceFrameGaps=0;
    std::array<double,CarCount> sampledSpeedKmh{};
    std::array<double,CarCount> sampledDistanceMeters{};
    std::array<double,CarCount> brakingSeconds{};
    std::array<double,CarCount> closestOpponentMeters{};
    bool imported=false;
    bool givesDrivingInput=false;
    bool changesOfficialTiming=false;
    bool changesAwards=false;
    bool grantsRecord=false;
    bool changesProgressSave=false;
};

class Session final {
public:
    Session() noexcept { Reset(); }
    void Reset() noexcept {
        timeline_.Reset();
        events_.Reset();
        index_.Reset();
        clips_.Reset();
        annotations_.Reset();
        statistics_={};
        traffic_={};
        quality_={};
        readout_={};
        sealed_=false;
        imported_=false;
    }
    bool Record(const Frame& frame) noexcept {
        if(sealed_)return false;
        const auto receipt=timeline_.Record(frame);
        if(!receipt.accepted)return false;
        // A broken event analysis never invalidates original sampled source.
        // Before sealing, it can be rebuilt from the canonical Timeline.
        if(!events_.Observe(frame))events_.Reset();
        return true;
    }
    bool Seal(bool imported=false) noexcept {
        if(sealed_||!timeline_.HasPlayback())return false;
        SessionStatistics statistics=AnalyzeSession(timeline_);
        TrafficStatistics traffic=AnalyzeTraffic(timeline_);
        EvidenceQuality quality=AnalyzeEvidence(timeline_,{},imported);
        if(!statistics.valid||!traffic.valid||!quality.valid ||
           !index_.Rebuild(timeline_) || !clips_.Bind(timeline_) ||
           !annotations_.Bind(timeline_))return false;
        // Rebuild events even after a previous early detector refusal.
        events_.Reset();
        for(std::size_t i=0;i<timeline_.Size();++i)
            if(!events_.Observe(*timeline_.At(i)))return false;
        statistics_=statistics;
        traffic_=traffic;
        quality_=quality;
        imported_=imported;
        readout_.valid=true;
        readout_.attempt=timeline_.First()->attempt;
        readout_.revision=timeline_.First()->revision;
        readout_.acceptedFrames=timeline_.Size();
        readout_.firstSeconds=timeline_.First()->activeSeconds;
        readout_.lastSeconds=timeline_.Last()->activeSeconds;
        readout_.quality=quality.grade;
        readout_.eventCount=events_.Size();
        readout_.sourceFrameGaps=quality.frameGaps;
        readout_.imported=imported;
        for(std::size_t i=0;i<CarCount;++i) {
            readout_.sampledSpeedKmh[i]=statistics.cars[i].speedKmh.mean;
            readout_.sampledDistanceMeters[i]=statistics.cars[i].distanceMeters;
            readout_.brakingSeconds[i]=statistics.cars[i].brakingSeconds;
            auto focus=FocusTraffic(traffic,static_cast<int>(i));
            if(!focus.valid)return false;
            readout_.closestOpponentMeters[i]=focus.nearestGapCm/100.0;
        }
        sealed_=true;
        return true;
    }
    bool Sealed() const noexcept {return sealed_;}
    bool Imported() const noexcept {return imported_;}
    const Timeline& Frames() const noexcept {return timeline_;}
    const SessionReadout& Readout() const noexcept {return readout_;}
    const EventJournal& Events() const noexcept {return events_;}
    const SessionStatistics& Statistics() const noexcept {return statistics_;}
    const TrafficStatistics& Traffic() const noexcept {return traffic_;}
    const EvidenceQuality& Quality() const noexcept {return quality_;}
    const FrameIndex& Index() const noexcept {return index_;}
    ClipEditor& Clips() noexcept {return clips_;}
    const ClipEditor& Clips() const noexcept {return clips_;}
    AnnotationNotebook& Notes() noexcept {return annotations_;}
    const AnnotationNotebook& Notes() const noexcept {return annotations_;}
    Observation Evaluate(double seconds) const noexcept {
        return sealed_ ? timeline_.Evaluate(seconds):Observation{};
    }
    bool LoadArchive(std::span<const std::uint8_t> bytes) noexcept {
        Reset();
        Timeline imported;
        const auto receipt=DecodeArchive(bytes,imported);
        if(!receipt.valid)return false;
        // Do not adopt partial or invalid snapshots. Imported sessions
        // always remain evidence-only, never native game state.
        for(std::size_t i=0;i<imported.Size();++i)
            if(!Record(*imported.At(i))) {Reset();return false;}
        if(!Seal(true)) {Reset();return false;}
        return true;
    }
    EncodedArchive SaveLocalArchive(const ArchivePolicy& policy) const {
        return sealed_?EncodeArchive(timeline_,policy):EncodedArchive{};
    }
private:
    Timeline timeline_{};
    EventJournal events_{};
    FrameIndex index_{};
    ClipEditor clips_{};
    AnnotationNotebook annotations_{};
    SessionStatistics statistics_{};
    TrafficStatistics traffic_{};
    EvidenceQuality quality_{};
    SessionReadout readout_{};
    bool sealed_=false;
    bool imported_=false;
};

} // namespace latebrake::studio
