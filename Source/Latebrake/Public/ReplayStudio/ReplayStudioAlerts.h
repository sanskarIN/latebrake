#pragma once
#include "ReplayStudio/ReplayStudioRivalDebrief.h"
#include "ReplayStudio/ReplayStudioSignal.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

// Configurable descriptive replay cues. No alert is a safety-system
// instruction and none is allowed to control a pawn or change a race.
inline constexpr std::size_t AlertCapacity=256;
inline constexpr std::size_t AlertTypes=7;

enum class AlertKind : std::uint8_t {
    BrakeOnset, LongBrakeHold, SharpSteering, NearbyCar,
    LowRoadEvidence, UnusuallyHighSpeed, MeasuredSideSlip
};
enum class AlertSeverity : std::uint8_t {
    Informational, Review, EvidenceLimited
};

struct AlertSettings final {
    double brakeOn=0.42;
    double brakeOff=0.15;
    double brakeHoldSeconds=0.60;
    double steeringOn=0.78;
    double steeringOff=0.45;
    double nearbyMeters=10.0;
    double nearbyExitMeters=14.0;
    double roadConfidenceOn=0.88;
    double roadConfidenceOff=0.92;
    double speedOnKmh=240.0;
    double speedOffKmh=220.0;
    double lateralSlipOn=0.25;
    double lateralSlipOff=0.15;
    double repeatDelaySeconds=0.25;
    bool signalIsAdvisoryOnly=true;
};
inline bool ValidAlertSettings(AlertSettings p) noexcept {
    return Finite(p.brakeOn)&&p.brakeOn>=0.2&&p.brakeOn<=1.0&&
        Finite(p.brakeOff)&&p.brakeOff>=0.0&&p.brakeOff<p.brakeOn&&
        Finite(p.brakeHoldSeconds)&&p.brakeHoldSeconds>=0.1&&
        p.brakeHoldSeconds<=5.0&&
        Finite(p.steeringOn)&&p.steeringOn>=0.2&&p.steeringOn<=1.0&&
        Finite(p.steeringOff)&&p.steeringOff>=0.0&&p.steeringOff<p.steeringOn&&
        Finite(p.nearbyMeters)&&p.nearbyMeters>=1.0&&p.nearbyMeters<=50.0&&
        Finite(p.nearbyExitMeters)&&p.nearbyExitMeters>p.nearbyMeters&&
        p.nearbyExitMeters<=75.0&&
        Finite(p.roadConfidenceOn)&&p.roadConfidenceOn>=0.8&&
        p.roadConfidenceOn<=1.0&&
        Finite(p.roadConfidenceOff)&&p.roadConfidenceOff>p.roadConfidenceOn&&
        p.roadConfidenceOff<=1.0&&
        Finite(p.speedOnKmh)&&p.speedOnKmh>=10.0&&p.speedOnKmh<=500.0&&
        Finite(p.speedOffKmh)&&p.speedOffKmh>=0.0&&
        p.speedOffKmh<p.speedOnKmh&&
        Finite(p.lateralSlipOn)&&p.lateralSlipOn>=0.05&&
        p.lateralSlipOn<=1.0&&
        Finite(p.lateralSlipOff)&&p.lateralSlipOff>=0.0&&
        p.lateralSlipOff<p.lateralSlipOn&&
        Finite(p.repeatDelaySeconds)&&p.repeatDelaySeconds>=0.0&&
        p.repeatDelaySeconds<=5.0&&p.signalIsAdvisoryOnly;
}

struct ReplayAlert final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::uint64_t sourceFrame=0;
    double seconds=0.0;
    int focus=-1;
    int other=-1;
    AlertKind kind=AlertKind::BrakeOnset;
    AlertSeverity severity=AlertSeverity::Informational;
    double measurement=0.0;
    double threshold=0.0;
    double evidenceConfidence=0.0;
    bool userAcknowledged=false;
    bool affectsPhysics=false;
    bool officialViolation=false;
};

struct AlertList final {
    bool valid=false;
    int focus=-1;
    std::uint64_t attempt=0;
    std::size_t count=0;
    std::uint64_t dropped=0;
    std::array<ReplayAlert,AlertCapacity> alerts{};
    const ReplayAlert* At(std::size_t i) const noexcept {
        return i<count?&alerts[i]:nullptr;
    }
};

inline bool ValidReplayAlert(const ReplayAlert& alert,
    const Timeline& timeline) noexcept {
    if(!alert.valid||alert.affectsPhysics||alert.officialViolation ||
       !ValidSlot(alert.focus)||
       (alert.other>=0&&(!ValidSlot(alert.other)||alert.other==alert.focus))||
       !Finite(alert.measurement)||!Finite(alert.threshold)||
       !Finite(alert.evidenceConfidence)||alert.evidenceConfidence<0.8||
       alert.evidenceConfidence>1.0||!timeline.HasPlayback()||
       alert.attempt!=timeline.First()->attempt)return false;
    auto frame=timeline.FindFrame(alert.sourceFrame);
    return frame&&timeline.At(*frame)->activeSeconds==alert.seconds;
}

inline AlertList AnalyzeReplayAlerts(const Timeline& timeline,int focus,
    AlertSettings p={}) noexcept {
    AlertList out;
    if(!timeline.HasPlayback()||!ValidSlot(focus)||!ValidAlertSettings(p))
        return out;
    out.focus=focus;
    out.attempt=timeline.First()->attempt;
    std::array<bool,AlertTypes> active{};
    std::array<double,AlertTypes> firstActive{};
    std::array<double,AlertTypes> lastEmission{};
    lastEmission.fill(-MaximumSeconds);
    const auto emit=[&](const Frame& frame,AlertKind kind,
        double measured,double bound,double confidence,int other=-1) {
        if(out.count>=AlertCapacity) {++out.dropped;return;}
        ReplayAlert alert;
        alert.valid=true;
        alert.attempt=out.attempt;
        alert.sourceFrame=frame.sourceFrame;
        alert.seconds=frame.activeSeconds;
        alert.focus=focus;
        alert.other=other;
        alert.kind=kind;
        alert.severity=kind==AlertKind::LowRoadEvidence?
            AlertSeverity::EvidenceLimited:AlertSeverity::Review;
        alert.measurement=measured;
        alert.threshold=bound;
        alert.evidenceConfidence=confidence;
        if(!ValidReplayAlert(alert,timeline))return;
        out.alerts[out.count++]=alert;
        lastEmission[static_cast<std::size_t>(kind)]=frame.activeSeconds;
    };
    const auto threshold=[&](const Frame& frame,AlertKind kind,
        bool enter,bool exit,double measured,double bound,
        double confidence,int other=-1) {
        const auto index=static_cast<std::size_t>(kind);
        if(!active[index] && enter) {
            active[index]=true;
            firstActive[index]=frame.activeSeconds;
            if(kind!=AlertKind::LongBrakeHold &&
               frame.activeSeconds-lastEmission[index]>=p.repeatDelaySeconds)
                emit(frame,kind,measured,bound,confidence,other);
        } else if(active[index]&&exit) {
            active[index]=false;
        }
        if(kind==AlertKind::LongBrakeHold && active[index] &&
           frame.activeSeconds-firstActive[index]>=p.brakeHoldSeconds &&
           frame.activeSeconds-lastEmission[index]>=p.repeatDelaySeconds)
            emit(frame,kind,measured,bound,confidence,other);
    };
    for(std::size_t i=0;i<timeline.Size();++i) {
        const Frame& frame=*timeline.At(i);
        if(ValidateFrame(frame)!=Reject::None)return {};
        const auto& car=frame.cars[static_cast<std::size_t>(focus)];
        const double confidence=car.roadConfidence;
        const double speed=SpeedKmh(Length(car.velocity));
        const double steering=std::abs(car.steering);
        const Point forward{std::cos(car.headingRadians),
                            std::sin(car.headingRadians),0.0};
        const Point right{-forward.y,forward.x,0.0};
        const double velocity=Length(car.velocity);
        const double slip=velocity>=1.0?
            std::abs(Dot(car.velocity,right)/velocity):0.0;
        double nearest=std::numeric_limits<double>::infinity();
        int other=-1;
        for(int j=0;j<static_cast<int>(CarCount);++j) {
            if(j==focus)continue;
            const double gap=Distance(car.position,
                frame.cars[static_cast<std::size_t>(j)].position)/100.0;
            if(gap<nearest){nearest=gap;other=j;}
        }
        if(i>0) {
            const Frame& prior=*timeline.At(i-1);
            if(ValidateTransition(prior,frame)!=Reject::None)return {};
        }
        threshold(frame,AlertKind::BrakeOnset,car.brake>=p.brakeOn,
            car.brake<=p.brakeOff,car.brake,p.brakeOn,confidence);
        threshold(frame,AlertKind::LongBrakeHold,car.brake>=p.brakeOn,
            car.brake<=p.brakeOff,car.brake,p.brakeHoldSeconds,confidence);
        threshold(frame,AlertKind::SharpSteering,steering>=p.steeringOn,
            steering<=p.steeringOff,steering,p.steeringOn,confidence);
        threshold(frame,AlertKind::NearbyCar,nearest<=p.nearbyMeters,
            nearest>=p.nearbyExitMeters,nearest,p.nearbyMeters,
            confidence,other);
        threshold(frame,AlertKind::LowRoadEvidence,
            confidence<=p.roadConfidenceOn,
            confidence>=p.roadConfidenceOff,confidence,
            p.roadConfidenceOn,confidence);
        threshold(frame,AlertKind::UnusuallyHighSpeed,speed>=p.speedOnKmh,
            speed<=p.speedOffKmh,speed,p.speedOnKmh,confidence);
        threshold(frame,AlertKind::MeasuredSideSlip,slip>=p.lateralSlipOn,
            slip<=p.lateralSlipOff,slip,p.lateralSlipOn,confidence);
    }
    out.valid=true;
    return out;
}

class AlertReview final {
public:
    bool Bind(const AlertList& list) noexcept {
        Reset();
        if(!list.valid||list.attempt==0||!ValidSlot(list.focus))return false;
        list_=list;
        return true;
    }
    void Reset() noexcept {list_={};acknowledged_.fill(false);}
    bool Acknowledge(std::size_t index,std::uint64_t attempt) noexcept {
        if(!list_.valid||index>=list_.count||attempt!=list_.attempt)return false;
        acknowledged_[index]=true;
        return true;
    }
    bool Acknowledged(std::size_t index) const noexcept {
        return list_.valid&&index<list_.count&&acknowledged_[index];
    }
    const AlertList& Read() const noexcept {return list_;}
private:
    AlertList list_{};
    std::array<bool,AlertCapacity> acknowledged_{};
};

} // namespace latebrake::studio
