#pragma once
#include "ReplayStudio/ReplayStudioTimeline.h"
#include "ReplayStudio/ReplayStudioStatistics.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

// Sanity checks for source-observed displacement and velocity. A residual is
// not evidence of a crash: physics integration, frame phase, banking and
// measurement delay can all produce differences in these read-only fields.
inline constexpr std::size_t TrajectoryFindingCapacity=32;

enum class TrajectoryConcern : std::uint8_t {
    LargeDisplacementResidual,
    HeadingDisagreement,
    NearZeroVelocityWithMotion,
    VelocitySignChange,
    WeakRoadConfidence,
    InsufficientSamples
};
inline const char* TrajectoryConcernName(TrajectoryConcern concern) noexcept {
    switch(concern) {
    case TrajectoryConcern::LargeDisplacementResidual:return "displacement-velocity-gap";
    case TrajectoryConcern::HeadingDisagreement:return "heading-displacement-gap";
    case TrajectoryConcern::NearZeroVelocityWithMotion:return "near-zero-velocity-with-motion";
    case TrajectoryConcern::VelocitySignChange:return "velocity-axis-change";
    case TrajectoryConcern::WeakRoadConfidence:return "lower-road-contact-confidence";
    case TrajectoryConcern::InsufficientSamples:return "limited-source-coverage";
    }
    return "unknown-observation";
}

struct TrajectoryPolicy final {
    double residualToleranceCm=25.0;
    double headingErrorRadians=0.80;
    double minimumMotionCm=20.0;
    double stationaryVelocityCmps=12.0;
    double strongVelocityCmps=150.0;
    double minimumRoadConfidence=0.90;
    std::size_t minimumSupportedIntervals=20;
    bool Valid() const noexcept {
        return Finite(residualToleranceCm)&&residualToleranceCm>=5.0&&
            residualToleranceCm<=300.0&&Finite(headingErrorRadians)&&
            headingErrorRadians>=0.1&&headingErrorRadians<=Pi&&
            Finite(minimumMotionCm)&&minimumMotionCm>=1.0&&
            minimumMotionCm<=300.0&&Finite(stationaryVelocityCmps)&&
            stationaryVelocityCmps>=0.0&&stationaryVelocityCmps<=100.0&&
            Finite(strongVelocityCmps)&&strongVelocityCmps>=stationaryVelocityCmps+1.0&&
            strongVelocityCmps<=5000.0&&Finite(minimumRoadConfidence)&&
            minimumRoadConfidence>=0.8&&minimumRoadConfidence<=1.0&&
            minimumSupportedIntervals>=1&&minimumSupportedIntervals<MaximumSamples;
    }
};

struct TrajectoryFinding final {
    bool valid=false;
    TrajectoryConcern concern=TrajectoryConcern::InsufficientSamples;
    int slot=-1;
    std::uint64_t firstSourceFrame=0;
    std::uint64_t lastSourceFrame=0;
    double sourceSeconds=0.0;
    double observedValue=0.0;
    double referenceThreshold=0.0;
    bool provenPhysicalIncident=false;
    bool changesPhysics=false;
};

struct TrajectoryCarReport final {
    bool valid=false;
    std::uint64_t actor=0;
    std::size_t intervals=0;
    std::size_t highResidualIntervals=0;
    std::size_t lowConfidenceIntervals=0;
    std::size_t headingDisagreements=0;
    std::size_t movementWithoutVelocity=0;
    std::size_t signChanges=0;
    double observedSeconds=0.0;
    double maximumResidualCm=0.0;
    double meanResidualCm=0.0;
    double maximumHeadingErrorRadians=0.0;
    double minimumConfidence=1.0;
    double observedDisplacementMeters=0.0;
    double velocityIntegratedMeters=0.0;
    bool validForFurtherInterpretation=false;
};

struct TrajectoryReport final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::uint64_t revision=0;
    std::size_t frames=0;
    std::size_t findings=0;
    std::size_t omittedFindings=0;
    std::array<TrajectoryCarReport,CarCount> cars{};
    std::array<TrajectoryFinding,TrajectoryFindingCapacity> observations{};
    bool allCarsSufficient=false;
    bool officialIncidentVerdicts=false;
    bool authoritativeContactDetermination=false;
    bool mutatesReplay=false;
    const TrajectoryFinding* At(std::size_t index) const noexcept {
        return index<findings?&observations[index]:nullptr;
    }
};

inline TrajectoryReport DiagnoseTrajectory(const Timeline& timeline,
    TrajectoryPolicy policy={}) noexcept {
    TrajectoryReport out;
    if(!policy.Valid()||timeline.Size()<2)return out;
    out.attempt=timeline.First()->attempt;
    out.revision=timeline.First()->revision;
    out.frames=timeline.Size();
    const auto record=[&](TrajectoryConcern concern,std::size_t slot,
        const Frame& first,const Frame& second,
        double measured,double threshold) noexcept {
        TrajectoryFinding finding;
        finding.valid=true;
        finding.concern=concern;
        finding.slot=static_cast<int>(slot);
        finding.firstSourceFrame=first.sourceFrame;
        finding.lastSourceFrame=second.sourceFrame;
        finding.sourceSeconds=second.activeSeconds;
        finding.observedValue=measured;
        finding.referenceThreshold=threshold;
        if(out.findings<TrajectoryFindingCapacity)
            out.observations[out.findings++]=finding;
        else ++out.omittedFindings;
    };
    for(std::size_t slot=0;slot<CarCount;++slot)
        out.cars[slot].actor=timeline.First()->cars[slot].actor;
    for(std::size_t index=1;index<timeline.Size();++index) {
        const auto& a=*timeline.At(index-1);
        const auto& b=*timeline.At(index);
        if(ValidateFrame(a)!=Reject::None||ValidateFrame(b)!=Reject::None||
           ValidateTransition(a,b)!=Reject::None)return {};
        const double dt=b.activeSeconds-a.activeSeconds;
        if(!Finite(dt)||dt<=TimeEpsilon)return {};
        for(std::size_t slot=0;slot<CarCount;++slot) {
            auto& report=out.cars[slot];
            const auto& before=a.cars[slot];
            const auto& after=b.cars[slot];
            const Point step=after.position-before.position;
            const Point predicted=(before.velocity+after.velocity)*(dt*0.5);
            const double residual=Distance(step,predicted);
            const double travelled=Length(step);
            const double integrated=Length(predicted);
            const double confidence=std::min(before.roadConfidence,
                after.roadConfidence);
            if(!Finite(residual)||!Finite(travelled)||
               !Finite(integrated)||!Finite(confidence))return {};
            ++report.intervals;
            report.observedSeconds+=dt;
            report.meanResidualCm+=residual;
            report.maximumResidualCm=std::max(report.maximumResidualCm,residual);
            report.minimumConfidence=std::min(report.minimumConfidence,confidence);
            report.observedDisplacementMeters+=travelled/100.0;
            report.velocityIntegratedMeters+=integrated/100.0;
            if(residual>policy.residualToleranceCm){
                ++report.highResidualIntervals;
                record(TrajectoryConcern::LargeDisplacementResidual,slot,a,b,
                    residual,policy.residualToleranceCm);
            }
            if(confidence<policy.minimumRoadConfidence){
                ++report.lowConfidenceIntervals;
                record(TrajectoryConcern::WeakRoadConfidence,slot,a,b,
                    confidence,policy.minimumRoadConfidence);
            }
            if(travelled>=policy.minimumMotionCm){
                const double heading=std::atan2(step.y,step.x);
                const double error=std::abs(WrapAngle(heading-after.headingRadians));
                if(!Finite(error))return {};
                report.maximumHeadingErrorRadians=
                    std::max(report.maximumHeadingErrorRadians,error);
                if(error>policy.headingErrorRadians){
                    ++report.headingDisagreements;
                    record(TrajectoryConcern::HeadingDisagreement,slot,a,b,
                        error,policy.headingErrorRadians);
                }
                if(Length(after.velocity)<policy.stationaryVelocityCmps){
                    ++report.movementWithoutVelocity;
                    record(TrajectoryConcern::NearZeroVelocityWithMotion,
                        slot,a,b,Length(after.velocity),policy.stationaryVelocityCmps);
                }
            }
            if(Dot(before.velocity,after.velocity)<0.0&&
               Length(before.velocity)>=policy.strongVelocityCmps&&
               Length(after.velocity)>=policy.strongVelocityCmps){
                ++report.signChanges;
                record(TrajectoryConcern::VelocitySignChange,slot,a,b,
                    Dot(before.velocity,after.velocity),0.0);
            }
        }
    }
    out.allCarsSufficient=true;
    for(auto& car:out.cars) {
        if(car.intervals==0)return {};
        car.meanResidualCm/=static_cast<double>(car.intervals);
        car.valid=Finite(car.meanResidualCm)&&
            Finite(car.observedDisplacementMeters)&&
            Finite(car.velocityIntegratedMeters)&&
            Finite(car.maximumHeadingErrorRadians)&&
            Finite(car.observedSeconds)&&car.observedSeconds>0.0;
        car.validForFurtherInterpretation=car.valid&&
            car.intervals>=policy.minimumSupportedIntervals&&
            car.minimumConfidence>=policy.minimumRoadConfidence&&
            car.highResidualIntervals*10<=car.intervals;
        out.allCarsSufficient&=car.validForFurtherInterpretation;
        if(!car.valid)return {};
    }
    out.valid=true;
    return out;
}

inline bool ValidateTrajectoryReport(const TrajectoryReport& report) noexcept {
    if(!report.valid||report.frames<2||report.frames>MaximumSamples||
       report.attempt==0||report.revision==0||
       report.findings>TrajectoryFindingCapacity||
       report.officialIncidentVerdicts||
       report.authoritativeContactDetermination||report.mutatesReplay)return false;
    for(const auto& car:report.cars) {
        if(!car.valid||car.actor==0||car.intervals!=report.frames-1||
           !Finite(car.meanResidualCm)||car.meanResidualCm<0.0||
           !Finite(car.maximumResidualCm)||car.maximumResidualCm<0.0||
           !Finite(car.minimumConfidence)||car.minimumConfidence<0.8||
           car.minimumConfidence>1.0||!Finite(car.observedSeconds)||
           car.observedSeconds<=0.0)return false;
    }
    for(std::size_t i=0;i<report.findings;++i){
        const auto& f=report.observations[i];
        if(!f.valid||!ValidSlot(f.slot)||f.firstSourceFrame==0||
           f.lastSourceFrame<=f.firstSourceFrame||
           !Finite(f.sourceSeconds)||f.sourceSeconds<=0||
           !Finite(f.observedValue)||!Finite(f.referenceThreshold)||
           f.changesPhysics||f.provenPhysicalIncident)return false;
    }
    return true;
}

} // namespace latebrake::studio
