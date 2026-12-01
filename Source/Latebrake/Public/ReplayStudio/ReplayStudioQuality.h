#pragma once
#include "ReplayStudio/ReplayStudioTraffic.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

enum class QualityGrade : std::uint8_t {
    NoEvidence, Poor, Limited, Useful, Strong
};

inline const char* QualityGradeName(QualityGrade quality) noexcept {
    switch(quality) {
    case QualityGrade::NoEvidence:return "no-evidence";
    case QualityGrade::Poor:return "poor";
    case QualityGrade::Limited:return "limited";
    case QualityGrade::Useful:return "useful";
    case QualityGrade::Strong:return "strong";
    }
    return "unknown";
}

enum class QualityIssue : std::uint32_t {
    None=0u,
    InsufficientFrames=1u<<0,
    ShortWindow=1u<<1,
    SourceFrameGaps=1u<<2,
    SamplingIrregularity=1u<<3,
    LowContactConfidence=1u<<4,
    NearPhysicalSpeedCap=1u<<5,
    MotionResidualHigh=1u<<6,
    SourceOnly=1u<<7,
    ImportedArchive=1u<<8,
    CannotVerifyNativeEngine=1u<<9
};

inline constexpr QualityIssue operator|(QualityIssue a,QualityIssue b) noexcept {
    return static_cast<QualityIssue>(static_cast<std::uint32_t>(a)|
                                     static_cast<std::uint32_t>(b));
}
inline bool HasIssue(QualityIssue all,QualityIssue value) noexcept {
    return (static_cast<std::uint32_t>(all)&static_cast<std::uint32_t>(value))!=0;
}

struct EvidencePolicy final {
    double minimumUsefulSeconds=1.5;
    double minimumStrongSeconds=6.0;
    double minimumUsefulCoverage=0.85;
    double minimumStrongCoverage=0.95;
    double minimumContactConfidence=0.88;
    double maximumClockDeviationSeconds=0.015;
    double maximumMotionResidualRatio=0.75;
    double maximumGapShare=0.03;
    bool provenanceTrusted=false;
    bool treatArchiveAsNative=false;
};

inline bool ValidEvidencePolicy(EvidencePolicy p) noexcept {
    return Finite(p.minimumUsefulSeconds)&&p.minimumUsefulSeconds>=0.1&&
        p.minimumUsefulSeconds<=20.0 &&
        Finite(p.minimumStrongSeconds)&&p.minimumStrongSeconds>=p.minimumUsefulSeconds&&
        p.minimumStrongSeconds<=40.0 &&
        Finite(p.minimumUsefulCoverage)&&p.minimumUsefulCoverage>=0.0&&
        p.minimumUsefulCoverage<=1.0 &&
        Finite(p.minimumStrongCoverage)&&
        p.minimumStrongCoverage>=p.minimumUsefulCoverage &&
        p.minimumStrongCoverage<=1.0 &&
        Finite(p.minimumContactConfidence)&&p.minimumContactConfidence>=0.8&&
        p.minimumContactConfidence<=1.0 &&
        Finite(p.maximumClockDeviationSeconds)&&
        p.maximumClockDeviationSeconds>=0.0&&p.maximumClockDeviationSeconds<=0.03&&
        Finite(p.maximumMotionResidualRatio)&&
        p.maximumMotionResidualRatio>=0.1&&p.maximumMotionResidualRatio<=1.0&&
        Finite(p.maximumGapShare)&&p.maximumGapShare>=0.0&&p.maximumGapShare<=0.5&&
        !p.provenanceTrusted&&!p.treatArchiveAsNative;
}

struct CarEvidenceQuality final {
    bool valid=false;
    std::uint64_t actor=0;
    std::uint64_t samples=0;
    std::uint64_t lowContactConfidenceSamples=0;
    double minimumContactConfidence=1.0;
    double maximumSpeedKmh=0.0;
    double maximumMotionResidualRatio=0.0;
    double meanContactConfidence=0.0;
    bool officialPhysicalEvidence=false;
};

struct EvidenceQuality final {
    bool valid=false;
    QualityGrade grade=QualityGrade::NoEvidence;
    QualityIssue issues=QualityIssue::None;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::uint64_t frames=0;
    std::uint64_t frameGaps=0;
    std::uint64_t jitteredIntervals=0;
    double firstSeconds=0.0;
    double lastSeconds=0.0;
    double sampledSeconds=0.0;
    double coverage=0.0;
    double minimumDeltaSeconds=0.0;
    double maximumDeltaSeconds=0.0;
    double averageDeltaSeconds=0.0;
    double totalClockDeviationSeconds=0.0;
    std::array<CarEvidenceQuality,CarCount> cars{};
    bool sourceOnly=true;
    bool imported=false;
    bool authenticatedByEngine=false;
    bool officialResultsEligible=false;
};

inline EvidenceQuality AnalyzeEvidence(const Timeline& timeline,
    EvidencePolicy policy={},bool imported=false) noexcept {
    EvidenceQuality out;
    if(!ValidEvidencePolicy(policy))return out;
    out.imported=imported;
    out.issues=QualityIssue::SourceOnly|QualityIssue::CannotVerifyNativeEngine;
    if(imported)out.issues=out.issues|QualityIssue::ImportedArchive;
    if(timeline.Size()<2) {
        out.issues=out.issues|QualityIssue::InsufficientFrames;
        return out;
    }
    const Frame* first=timeline.First();
    const Frame* last=timeline.Last();
    if(!first||!last)return out;
    out.attempt=first->attempt;
    out.revision=first->revision;
    out.firstSeconds=first->activeSeconds;
    out.lastSeconds=last->activeSeconds;
    out.frames=timeline.Size();
    out.minimumDeltaSeconds=std::numeric_limits<double>::infinity();
    for(std::size_t slot=0;slot<CarCount;++slot) {
        auto& row=out.cars[slot];
        row.actor=first->cars[slot].actor;
        row.minimumContactConfidence=1.0;
    }
    double totalDelta=0.0;
    for(std::size_t i=0;i<timeline.Size();++i) {
        const Frame* current=timeline.At(i);
        if(!current||ValidateFrame(*current)!=Reject::None ||
           current->attempt!=out.attempt||current->revision!=out.revision)
            return {};
        for(std::size_t slot=0;slot<CarCount;++slot) {
            const auto& car=current->cars[slot];
            auto& quality=out.cars[slot];
            if(car.actor!=quality.actor)return {};
            ++quality.samples;
            quality.minimumContactConfidence=std::min(
                quality.minimumContactConfidence,car.roadConfidence);
            quality.meanContactConfidence+=car.roadConfidence;
            if(car.roadConfidence<policy.minimumContactConfidence)
                ++quality.lowContactConfidenceSamples;
            quality.maximumSpeedKmh=std::max(quality.maximumSpeedKmh,
                SpeedKmh(Length(car.velocity)));
        }
        if(i==0)continue;
        const Frame* previous=timeline.At(i-1);
        if(ValidateTransition(*previous,*current)!=Reject::None)return {};
        const double dt=current->activeSeconds-previous->activeSeconds;
        out.sampledSeconds+=dt;
        totalDelta+=dt;
        out.minimumDeltaSeconds=std::min(out.minimumDeltaSeconds,dt);
        out.maximumDeltaSeconds=std::max(out.maximumDeltaSeconds,dt);
        const double clockError=std::abs(current->deltaSeconds-dt);
        out.totalClockDeviationSeconds+=clockError;
        if(clockError>policy.maximumClockDeviationSeconds)
            ++out.jitteredIntervals;
        const std::uint64_t sourceDifference=
            current->sourceFrame-previous->sourceFrame;
        if(sourceDifference>1)out.frameGaps+=sourceDifference-1;
        for(std::size_t slot=0;slot<CarCount;++slot) {
            const auto& a=previous->cars[slot];
            const auto& b=current->cars[slot];
            const double observed=Distance(a.position,b.position);
            const double maximum=dt*std::max(Length(a.velocity),Length(b.velocity))+
                PositionErrorMarginCm;
            if(maximum>0.0)out.cars[slot].maximumMotionResidualRatio=
                std::max(out.cars[slot].maximumMotionResidualRatio,
                    observed/maximum);
        }
    }
    const double totalClock=out.lastSeconds-out.firstSeconds;
    if(!Finite(totalClock)||totalClock<=0.0)return {};
    out.averageDeltaSeconds=totalDelta/static_cast<double>(timeline.Size()-1);
    const double potential=static_cast<double>(out.frames+out.frameGaps);
    out.coverage=potential>0.0?static_cast<double>(out.frames)/potential:0.0;
    bool contactOkay=true, speedOkay=true,residualOkay=true;
    for(auto& car:out.cars) {
        car.meanContactConfidence/=static_cast<double>(car.samples);
        car.valid=car.samples==out.frames && Finite(car.meanContactConfidence) &&
            Finite(car.maximumSpeedKmh)&&Finite(car.maximumMotionResidualRatio);
        if(!car.valid)return {};
        contactOkay&=car.lowContactConfidenceSamples==0;
        speedOkay&=car.maximumSpeedKmh<0.95*SpeedKmh(MaximumSpeedCmps);
        residualOkay&=car.maximumMotionResidualRatio<policy.maximumMotionResidualRatio;
    }
    if(out.sampledSeconds<policy.minimumUsefulSeconds)
        out.issues=out.issues|QualityIssue::ShortWindow;
    if(out.frameGaps>0)out.issues=out.issues|QualityIssue::SourceFrameGaps;
    if(out.jitteredIntervals>0)out.issues=out.issues|QualityIssue::SamplingIrregularity;
    if(!contactOkay)out.issues=out.issues|QualityIssue::LowContactConfidence;
    if(!speedOkay)out.issues=out.issues|QualityIssue::NearPhysicalSpeedCap;
    if(!residualOkay)out.issues=out.issues|QualityIssue::MotionResidualHigh;
    const double gapShare=potential>0.0?out.frameGaps/potential:1.0;
    if(out.sampledSeconds<policy.minimumUsefulSeconds||
       out.coverage<policy.minimumUsefulCoverage||
       gapShare>policy.maximumGapShare)
        out.grade=QualityGrade::Poor;
    else if(!contactOkay||!residualOkay||out.jitteredIntervals>0||!speedOkay)
        out.grade=QualityGrade::Limited;
    else if(out.sampledSeconds>=policy.minimumStrongSeconds &&
        out.coverage>=policy.minimumStrongCoverage)
        out.grade=QualityGrade::Strong;
    else out.grade=QualityGrade::Useful;
    out.valid=true;
    return out;
}

} // namespace latebrake::studio
