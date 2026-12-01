#pragma once
#include "ReplayStudio/ReplayStudioSession.h"
#include "ReplayStudio/ReplayStudioAccessibility.h"
#include "ReplayStudio/ReplayStudioTelemetry.h"
#include "ReplayStudio/ReplayStudioFrameAudit.h"
#include "ReplayStudio/ReplayStudioRivalDebrief.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace latebrake::studio {

inline constexpr std::size_t DashboardCards=8;
inline constexpr std::size_t DashboardTabs=5;
enum class DashboardTab : std::uint8_t {
    Overview, Traffic, Telemetry, Storyboard, Evidence
};
enum class DashboardAction : std::uint8_t {
    NextTab, PreviousTab, SelectTab, FocusNext, FocusPrevious,
    ChannelNext, ChannelPrevious, ToggleCompact, ToggleMotion,
    SelectRange, ResetRange
};
enum class DashboardMetric : std::uint8_t {
    Frames, CoverageSeconds, MeanSpeedKmh, MaximumSpeedKmh,
    BrakingSeconds, ObservedDistanceMeters, NearestRivalMeters,
    CloseTrafficSeconds, SourceGaps, Events, RoadConfidence,
    SampleQuality, MeanResidualCm, HeadingRate, FocusSlot
};
inline const char* DashboardMetricName(DashboardMetric metric) noexcept {
    switch(metric) {
    case DashboardMetric::Frames:return "Recorded frames";
    case DashboardMetric::CoverageSeconds:return "Sampled seconds";
    case DashboardMetric::MeanSpeedKmh:return "Mean speed (km/h)";
    case DashboardMetric::MaximumSpeedKmh:return "Peak speed (km/h)";
    case DashboardMetric::BrakingSeconds:return "Observed braking (s)";
    case DashboardMetric::ObservedDistanceMeters:return "Observed distance (m)";
    case DashboardMetric::NearestRivalMeters:return "Closest observed car (m)";
    case DashboardMetric::CloseTrafficSeconds:return "Near traffic (s)";
    case DashboardMetric::SourceGaps:return "Source frame gaps";
    case DashboardMetric::Events:return "Descriptive events";
    case DashboardMetric::RoadConfidence:return "Minimum contact confidence";
    case DashboardMetric::SampleQuality:return "Evidence grade";
    case DashboardMetric::MeanResidualCm:return "Mean motion residual (cm)";
    case DashboardMetric::HeadingRate:return "Peak heading rate (deg/s)";
    case DashboardMetric::FocusSlot:return "Focused vehicle";
    }
    return "Unavailable";
}

struct DashboardMetricCard final {
    bool valid=false;
    DashboardMetric metric=DashboardMetric::Frames;
    double value=0.0;
    bool approximate=true;
    bool official=false;
    const char* label="";
};
struct DashboardSnapshot final {
    bool valid=false;
    bool compact=false;
    bool reducedMotion=false;
    bool readOnly=true;
    bool changesOfficialRace=false;
    DashboardTab tab=DashboardTab::Overview;
    TelemetryChannel channel=TelemetryChannel::SpeedKmh;
    int focus=0;
    std::uint64_t attempt=0;
    std::uint64_t acceptedFrames=0;
    double firstSeconds=0.0;
    double lastSeconds=0.0;
    double selectedStart=0.0;
    double selectedEnd=0.0;
    std::array<DashboardMetricCard,DashboardCards> cards{};
    std::size_t cardCount=0;
    std::uint64_t revision=0;
    bool provenanceAuthenticated=false;
};

struct DashboardCommand final {
    DashboardAction action=DashboardAction::NextTab;
    std::uint64_t sequence=0;
    std::uint64_t attempt=0;
    int tab=0;
    TimeRange range{};
    bool locallyFocused=false;
    bool resultsMenuVisible=false;
    bool gameIsPaused=false;
};

class DashboardController final {
public:
    void Reset() noexcept {
        attempt_=revision_=sequence_=0;
        lastFrame_=0;
        first_=last_=0.0;
        selected_={};
        tab_=DashboardTab::Overview;
        focus_=0;
        channel_=TelemetryChannel::SpeedKmh;
        compact_=false;
        reducedMotion_=false;
        valid_=false;
    }
    bool Bind(const Session& session) noexcept {
        const auto& view=session.Readout();
        if(!session.Sealed() || !view.valid || view.imported ||
           view.acceptedFrames<2 || view.lastSeconds<=view.firstSeconds) {
            Reset();return false;
        }
        if(!valid_||attempt_!=view.attempt||lastFrame_!=
           session.Frames().Last()->sourceFrame) {
            Reset();
            valid_=true;
            attempt_=view.attempt;
            lastFrame_=session.Frames().Last()->sourceFrame;
            first_=view.firstSeconds;
            last_=view.lastSeconds;
            selected_={first_,last_};
        }
        return true;
    }
    void Configure(bool compact,bool reducedMotion) noexcept {
        compact_=compact;
        reducedMotion_=reducedMotion;
    }
    bool Act(const DashboardCommand& cmd,const Session& session) noexcept {
        if(!valid_||!session.Sealed()||cmd.attempt!=attempt_||
           cmd.sequence<=sequence_||!cmd.locallyFocused||
           !cmd.resultsMenuVisible||session.Readout().attempt!=attempt_||
           cmd.gameIsPaused)return false;
        DashboardTab nextTab=tab_;
        TelemetryChannel nextChannel=channel_;
        int nextFocus=focus_;
        TimeRange nextRange=selected_;
        bool nextCompact=compact_,nextMotion=reducedMotion_;
        switch(cmd.action) {
        case DashboardAction::NextTab:
            nextTab=static_cast<DashboardTab>((static_cast<int>(tab_)+1)%
                static_cast<int>(DashboardTabs));break;
        case DashboardAction::PreviousTab:
            nextTab=static_cast<DashboardTab>((static_cast<int>(tab_)+
                static_cast<int>(DashboardTabs)-1)%
                static_cast<int>(DashboardTabs));break;
        case DashboardAction::SelectTab:
            if(cmd.tab<0||cmd.tab>=static_cast<int>(DashboardTabs))return false;
            nextTab=static_cast<DashboardTab>(cmd.tab);break;
        case DashboardAction::FocusNext:
            nextFocus=(focus_+1)%static_cast<int>(CarCount);break;
        case DashboardAction::FocusPrevious:
            nextFocus=(focus_+static_cast<int>(CarCount)-1)%
                static_cast<int>(CarCount);break;
        case DashboardAction::ChannelNext:
            nextChannel=static_cast<TelemetryChannel>((static_cast<int>(channel_)+1)%9);
            break;
        case DashboardAction::ChannelPrevious:
            nextChannel=static_cast<TelemetryChannel>((static_cast<int>(channel_)+8)%9);
            break;
        case DashboardAction::ToggleCompact:nextCompact=!compact_;break;
        case DashboardAction::ToggleMotion:nextMotion=!reducedMotion_;break;
        case DashboardAction::ResetRange:nextRange={first_,last_};break;
        case DashboardAction::SelectRange:
            if(!cmd.range.Valid()||cmd.range.start<first_||
               cmd.range.end>last_||cmd.range.Duration()<0.05)return false;
            nextRange=cmd.range;break;
        }
        sequence_=cmd.sequence;
        ++revision_;
        tab_=nextTab;
        channel_=nextChannel;
        focus_=nextFocus;
        selected_=nextRange;
        compact_=nextCompact;
        reducedMotion_=nextMotion;
        return true;
    }
    DashboardSnapshot Present(const Session& session) const noexcept {
        DashboardSnapshot out;
        if(!valid_||!session.Sealed()||session.Imported()||
           attempt_!=session.Readout().attempt||
           lastFrame_!=session.Frames().Last()->sourceFrame)return out;
        const auto& view=session.Readout();
        const auto& stats=session.Statistics();
        const auto& traffic=session.Traffic();
        const auto& quality=session.Quality();
        if(!stats.valid||!traffic.valid||!quality.valid)return out;
        const auto& focusStats=stats.cars[static_cast<std::size_t>(focus_)];
        auto focusTraffic=FocusTraffic(traffic,focus_);
        if(!focusTraffic.valid)return out;
        const auto ledger=AuditTimeline(session.Frames());
        if(!ledger.valid)return out;
        out.valid=true;
        out.compact=compact_;
        out.reducedMotion=reducedMotion_;
        out.tab=tab_;
        out.channel=channel_;
        out.focus=focus_;
        out.attempt=attempt_;
        out.acceptedFrames=view.acceptedFrames;
        out.firstSeconds=first_;
        out.lastSeconds=last_;
        out.selectedStart=selected_.start;
        out.selectedEnd=selected_.end;
        out.revision=revision_;
        const auto append=[&](DashboardMetric id,double value) {
            if(out.cardCount>=DashboardCards||!Finite(value))return;
            out.cards[out.cardCount++]={true,id,value,true,false,
                DashboardMetricName(id)};
        };
        switch(tab_) {
        case DashboardTab::Overview:
            append(DashboardMetric::Frames,static_cast<double>(view.acceptedFrames));
            append(DashboardMetric::CoverageSeconds,last_-first_);
            append(DashboardMetric::MeanSpeedKmh,focusStats.speedKmh.mean);
            append(DashboardMetric::MaximumSpeedKmh,focusStats.speedKmh.maximum);
            append(DashboardMetric::BrakingSeconds,focusStats.brakingSeconds);
            append(DashboardMetric::ObservedDistanceMeters,focusStats.distanceMeters);
            append(DashboardMetric::NearestRivalMeters,focusTraffic.nearestGapCm/100.0);
            append(DashboardMetric::Events,static_cast<double>(view.eventCount));
            break;
        case DashboardTab::Traffic:
            append(DashboardMetric::NearestRivalMeters,focusTraffic.nearestGapCm/100.0);
            append(DashboardMetric::CloseTrafficSeconds,focusTraffic.totalProximitySeconds);
            append(DashboardMetric::MeanSpeedKmh,focusStats.speedKmh.mean);
            append(DashboardMetric::Frames,static_cast<double>(view.acceptedFrames));
            break;
        case DashboardTab::Telemetry:
            append(DashboardMetric::MeanSpeedKmh,focusStats.speedKmh.mean);
            append(DashboardMetric::MaximumSpeedKmh,focusStats.speedKmh.maximum);
            append(DashboardMetric::BrakingSeconds,focusStats.brakingSeconds);
            append(DashboardMetric::ObservedDistanceMeters,focusStats.distanceMeters);
            break;
        case DashboardTab::Storyboard:
            append(DashboardMetric::Events,static_cast<double>(view.eventCount));
            append(DashboardMetric::CoverageSeconds,last_-first_);
            append(DashboardMetric::Frames,static_cast<double>(view.acceptedFrames));
            break;
        case DashboardTab::Evidence:
            append(DashboardMetric::SourceGaps,static_cast<double>(ledger.skippedSourceFrames));
            append(DashboardMetric::RoadConfidence,ledger.minimumRoadConfidence);
            append(DashboardMetric::SampleQuality,static_cast<double>(quality.grade));
            append(DashboardMetric::MeanResidualCm,ledger.meanResidualCm);
            append(DashboardMetric::HeadingRate,ledger.peakHeadingRate*180.0/Pi);
            append(DashboardMetric::Frames,static_cast<double>(view.acceptedFrames));
            break;
        }
        return out;
    }
private:
    std::uint64_t attempt_=0;
    std::uint64_t lastFrame_=0;
    std::uint64_t sequence_=0;
    std::uint64_t revision_=0;
    double first_=0.0;
    double last_=0.0;
    TimeRange selected_{};
    DashboardTab tab_=DashboardTab::Overview;
    TelemetryChannel channel_=TelemetryChannel::SpeedKmh;
    int focus_=0;
    bool compact_=false;
    bool reducedMotion_=false;
    bool valid_=false;
};

} // namespace latebrake::studio
