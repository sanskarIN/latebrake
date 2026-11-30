#pragma once
#include "ReplayStudio/ReplayStudioTimeline.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace latebrake::studio {

enum class CameraShot : std::uint8_t {
    Chase, Bonnet, LeftSide, RightSide, HighAerial, Rearward,
    Orbit, TracksideSuggestion
};

inline const char* CameraShotName(CameraShot shot) noexcept {
    switch(shot) {
    case CameraShot::Chase:return "chase";
    case CameraShot::Bonnet:return "bonnet";
    case CameraShot::LeftSide:return "left-side";
    case CameraShot::RightSide:return "right-side";
    case CameraShot::HighAerial:return "high-aerial";
    case CameraShot::Rearward:return "rearward";
    case CameraShot::Orbit:return "orbit";
    case CameraShot::TracksideSuggestion:return "trackside-suggestion";
    }
    return "unknown";
}

struct CameraSettings final {
    double chaseDistanceCm=680.0;
    double chaseHeightCm=300.0;
    double bonnetAheadCm=170.0;
    double bonnetHeightCm=105.0;
    double sideDistanceCm=700.0;
    double sideHeightCm=310.0;
    double aerialDistanceCm=1600.0;
    double aerialHeightCm=1800.0;
    double orbitRadiusCm=900.0;
    double orbitHeightCm=470.0;
    double targetLeadSeconds=0.15;
    double maximumTargetLeadCm=900.0;
    double minimumFovDegrees=50.0;
    double maximumFovDegrees=98.0;
    double baseFovDegrees=68.0;
    double speedFovGainDegrees=23.0;
    double positionSmoothingRate=6.0;
    double directionSmoothingRate=7.5;
    double fovSmoothingRate=4.0;
    double maximumFrameSeconds=0.10;
    bool visualOnly=true;
    bool allowNativeCameraMutation=false;
};

inline bool ValidCameraSettings(CameraSettings s) noexcept {
    return Finite(s.chaseDistanceCm)&&s.chaseDistanceCm>=250.0&&s.chaseDistanceCm<=2000.0&&
        Finite(s.chaseHeightCm)&&s.chaseHeightCm>=100.0&&s.chaseHeightCm<=1200.0&&
        Finite(s.bonnetAheadCm)&&s.bonnetAheadCm>=0.0&&s.bonnetAheadCm<=600.0&&
        Finite(s.bonnetHeightCm)&&s.bonnetHeightCm>=10.0&&s.bonnetHeightCm<=300.0&&
        Finite(s.sideDistanceCm)&&s.sideDistanceCm>=300.0&&s.sideDistanceCm<=2000.0&&
        Finite(s.sideHeightCm)&&s.sideHeightCm>=80.0&&s.sideHeightCm<=1200.0&&
        Finite(s.aerialDistanceCm)&&s.aerialDistanceCm>=500.0&&s.aerialDistanceCm<=5000.0&&
        Finite(s.aerialHeightCm)&&s.aerialHeightCm>=500.0&&s.aerialHeightCm<=5000.0&&
        Finite(s.orbitRadiusCm)&&s.orbitRadiusCm>=250.0&&s.orbitRadiusCm<=2000.0&&
        Finite(s.orbitHeightCm)&&s.orbitHeightCm>=50.0&&s.orbitHeightCm<=1500.0&&
        Finite(s.targetLeadSeconds)&&s.targetLeadSeconds>=0.0&&s.targetLeadSeconds<=0.5&&
        Finite(s.maximumTargetLeadCm)&&s.maximumTargetLeadCm>=0.0&&s.maximumTargetLeadCm<=2000.0&&
        Finite(s.minimumFovDegrees)&&s.minimumFovDegrees>=30.0&&s.minimumFovDegrees<=85.0&&
        Finite(s.maximumFovDegrees)&&s.maximumFovDegrees>=s.minimumFovDegrees+5.0&&
        s.maximumFovDegrees<=120.0&&
        Finite(s.baseFovDegrees)&&s.baseFovDegrees>=s.minimumFovDegrees&&
        s.baseFovDegrees<=s.maximumFovDegrees&&
        Finite(s.speedFovGainDegrees)&&s.speedFovGainDegrees>=0.0&&s.speedFovGainDegrees<=50.0&&
        Finite(s.positionSmoothingRate)&&s.positionSmoothingRate>=0.1&&s.positionSmoothingRate<=40.0&&
        Finite(s.directionSmoothingRate)&&s.directionSmoothingRate>=0.1&&s.directionSmoothingRate<=40.0&&
        Finite(s.fovSmoothingRate)&&s.fovSmoothingRate>=0.1&&s.fovSmoothingRate<=40.0&&
        Finite(s.maximumFrameSeconds)&&s.maximumFrameSeconds>0.0&&s.maximumFrameSeconds<=0.25&&
        s.visualOnly&&!s.allowNativeCameraMutation;
}

struct CameraRequest final {
    const Observation* observation=nullptr;
    int focusSlot=0;
    CameraShot shot=CameraShot::Chase;
    double orbitPhaseRadians=0.0;
    double observedDeltaSeconds=0.05;
    bool userAllowedCameraPreview=false;
    bool simulatedCameraInstalled=false;
};

struct CameraPose final {
    bool valid=false;
    std::uint64_t attempt=0;
    std::uint64_t actor=0;
    double seconds=0.0;
    CameraShot shot=CameraShot::Chase;
    Point origin{};
    Point lookAt{};
    double yawRadians=0.0;
    double pitchRadians=0.0;
    double horizontalFovDegrees=0.0;
    double targetDistanceCm=0.0;
    bool collisionAvoidanceVerified=false;
    bool nativeCameraInstalled=false;
    bool sceneMutationIssued=false;
    bool changesDrivingControls=false;
};

inline bool ValidCameraPose(const CameraPose& p) noexcept {
    return p.valid && p.actor!=0 && p.attempt!=0 &&
        Finite(p.seconds)&&p.seconds>0.0&&p.seconds<=MaximumSeconds&&
        Bounded(p.origin,MaximumPositionCm+10'000.0) &&
        Bounded(p.lookAt,MaximumPositionCm+10'000.0) &&
        Finite(p.yawRadians) && Finite(p.pitchRadians) &&
        Finite(p.horizontalFovDegrees)&&p.horizontalFovDegrees>=30.0 &&
        p.horizontalFovDegrees<=120.0 && Finite(p.targetDistanceCm) &&
        p.targetDistanceCm>=20.0 && p.targetDistanceCm<=20'000.0 &&
        !p.collisionAvoidanceVerified && !p.nativeCameraInstalled &&
        !p.sceneMutationIssued && !p.changesDrivingControls;
}

inline CameraPose PlanCamera(const CameraRequest& request,
    const CameraSettings& settings={}) noexcept {
    CameraPose result;
    if(!ValidCameraSettings(settings)||!request.userAllowedCameraPreview||
       request.simulatedCameraInstalled||!request.observation||
       !ValidObservation(*request.observation)||!ValidSlot(request.focusSlot)||
       !Finite(request.orbitPhaseRadians)||
       !Finite(request.observedDeltaSeconds)||
       request.observedDeltaSeconds<0.0||
       request.observedDeltaSeconds>settings.maximumFrameSeconds)return result;
    const auto& sample=request.observation->cars[static_cast<std::size_t>(request.focusSlot)];
    const double c=std::cos(sample.headingRadians);
    const double s=std::sin(sample.headingRadians);
    const Point forward{c,s,0.0};
    const Point side{-s,c,0.0};
    const Point up{0.0,0.0,1.0};
    const double speed=Length(sample.velocity);
    const double lead=std::min(settings.maximumTargetLeadCm,
        speed*settings.targetLeadSeconds);
    const Point target=sample.position+forward*lead+up*130.0;
    Point origin=sample.position;
    Point lookAt=target;
    switch(request.shot) {
    case CameraShot::Chase:
        origin=sample.position-forward*settings.chaseDistanceCm+
            up*settings.chaseHeightCm;
        break;
    case CameraShot::Bonnet:
        origin=sample.position+forward*settings.bonnetAheadCm+
            up*settings.bonnetHeightCm;
        lookAt=target+forward*500.0;
        break;
    case CameraShot::LeftSide:
        origin=sample.position-side*settings.sideDistanceCm+
            up*settings.sideHeightCm;
        break;
    case CameraShot::RightSide:
        origin=sample.position+side*settings.sideDistanceCm+
            up*settings.sideHeightCm;
        break;
    case CameraShot::HighAerial:
        origin=sample.position-forward*settings.aerialDistanceCm+
            up*settings.aerialHeightCm;
        break;
    case CameraShot::Rearward:
        origin=sample.position+forward*settings.chaseDistanceCm+
            up*settings.chaseHeightCm;
        lookAt=sample.position-forward*lead;
        break;
    case CameraShot::Orbit:
        origin=sample.position+
            Point{std::cos(request.orbitPhaseRadians)*settings.orbitRadiusCm,
                  std::sin(request.orbitPhaseRadians)*settings.orbitRadiusCm,
                  settings.orbitHeightCm};
        break;
    case CameraShot::TracksideSuggestion:
        origin=sample.position+side*1400.0+up*350.0;
        break;
    default:
        return result;
    }
    const Point line=lookAt-origin;
    const double horizontal=std::hypot(line.x,line.y);
    const double distance=Length(line);
    if(!Finite(distance)||distance<20.0||distance>20'000.0||
       !Finite(horizontal))return {};
    result.valid=true;
    result.attempt=request.observation->attempt;
    result.actor=sample.actor;
    result.seconds=request.observation->seconds;
    result.shot=request.shot;
    result.origin=origin;
    result.lookAt=lookAt;
    result.yawRadians=std::atan2(line.y,line.x);
    result.pitchRadians=std::atan2(line.z,horizontal);
    result.targetDistanceCm=distance;
    result.horizontalFovDegrees=std::clamp(settings.baseFovDegrees+
        settings.speedFovGainDegrees*Clamp01(SpeedKmh(speed)/250.0),
        settings.minimumFovDegrees,settings.maximumFovDegrees);
    result.valid=ValidCameraPose(result);
    return result;
}

class CameraSmoother final {
public:
    void Reset() noexcept {last_={};lastClock_=0.0;}
    const CameraPose& Last() const noexcept {return last_;}
    CameraPose Observe(const CameraPose& proposed,
        const CameraSettings& settings={}) noexcept {
        if(!ValidCameraSettings(settings)||!ValidCameraPose(proposed)) {
            Reset();return {};
        }
        if(!last_.valid||last_.actor!=proposed.actor||
           last_.attempt!=proposed.attempt||last_.shot!=proposed.shot) {
            last_=proposed;
            lastClock_=proposed.seconds;
            return last_;
        }
        const double dt=proposed.seconds-lastClock_;
        if(!Finite(dt)||dt<=0.0||dt>settings.maximumFrameSeconds) {
            last_=proposed;
            lastClock_=proposed.seconds;
            return last_;
        }
        const double alphaPosition=1.0-std::exp(-dt*settings.positionSmoothingRate);
        const double alphaDirection=1.0-std::exp(-dt*settings.directionSmoothingRate);
        const double alphaFov=1.0-std::exp(-dt*settings.fovSmoothingRate);
        CameraPose next=proposed;
        next.origin=last_.origin+(proposed.origin-last_.origin)*alphaPosition;
        next.lookAt=last_.lookAt+(proposed.lookAt-last_.lookAt)*alphaPosition;
        const Point direction=next.lookAt-next.origin;
        const double horizontal=std::hypot(direction.x,direction.y);
        next.yawRadians=WrapAngle(last_.yawRadians+
            alphaDirection*WrapAngle(proposed.yawRadians-last_.yawRadians));
        next.pitchRadians=last_.pitchRadians+
            alphaDirection*(proposed.pitchRadians-last_.pitchRadians);
        next.horizontalFovDegrees=last_.horizontalFovDegrees+
            alphaFov*(proposed.horizontalFovDegrees-last_.horizontalFovDegrees);
        next.targetDistanceCm=Length(direction);
        if(!Finite(horizontal)||!ValidCameraPose(next)) {
            Reset();return {};
        }
        last_=next;
        lastClock_=proposed.seconds;
        return last_;
    }
private:
    CameraPose last_{};
    double lastClock_=0.0;
};

} // namespace latebrake::studio
