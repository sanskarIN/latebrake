#pragma once
#include "ReplayStudio/ReplayStudioSession.h"
#include "Racing/FleetReplayCapture.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>

namespace latebrake::studio {

// Engine-neutral copy bridge: only authentic frozen samples from the
// existing six-car capture are admissible. Imported archives never appear
// here, even if their binary contents look structurally identical.
inline Frame ConvertPhysicalFrame(
    const latebrake::PhysicalReplayFrame& native) noexcept {
    Frame frame;
    frame.attempt=native.Session;
    frame.revision=native.SessionRevision;
    frame.sourceFrame=native.SourceFrame;
    frame.activeSeconds=native.ActiveClockSeconds;
    frame.deltaSeconds=native.SourceDeltaSeconds;
    frame.allSixActorsObserved=native.AllSixEngineActorsObserved;
    frame.sourceOnly=native.SourceOnly;
    for(std::size_t i=0;i<CarCount;++i) {
        const auto& a=native.Cars[i];
        auto& b=frame.cars[i];
        b.actor=a.Actor;
        b.position={a.WorldXcm,a.WorldYcm,a.WorldZcm};
        b.velocity={a.VelocityXcmps,a.VelocityYcmps,a.VelocityZcmps};
        b.headingRadians=a.HeadingRadians;
        b.steering=a.SteeringNormalized;
        b.throttle=a.ThrottleNormalized;
        b.brake=a.BrakeNormalized;
        b.roadConfidence=a.RoadContactConfidence;
        b.physicalBodyObserved=a.ActualChaosBodyObserved;
        b.roadContactObserved=a.OriginalRoadPhysicalContact;
        b.engineClockRunning=a.EngineClockRunning;
    }
    return frame;
}

// Caller must call after FleetReplayCapture::Freeze. The capture is still
// the only owner of authoritative admission. No mutable simulation API is
// reachable from the resulting Session.
inline std::unique_ptr<Session> BuildFromFrozenCapture(
    const latebrake::FleetReplayCapture& capture) noexcept {
    const auto review=capture.FrozenReview();
    if(!review.Valid || !review.Coverage.Frozen ||
       review.Coverage.RetainedFrames<2 ||
       review.Coverage.RetainedFrames>MaximumSamples)return nullptr;
    auto session=std::unique_ptr<Session>(new(std::nothrow) Session{});
    if(!session)return nullptr;
    for(std::size_t i=0;i<review.Coverage.RetainedFrames;++i) {
        latebrake::PhysicalReplayFrame native;
        if(!capture.TryReadFrozenFrame(i,native))return nullptr;
        auto frame=ConvertPhysicalFrame(native);
        if(ValidateFrame(frame)!=Reject::None ||
           frame.attempt!=review.Attempt ||
           !session->Record(frame))return nullptr;
    }
    if(!session->Seal(false))return nullptr;
    if(session->Readout().acceptedFrames!=review.Coverage.RetainedFrames ||
       session->Readout().attempt!=review.Attempt ||
       std::abs(session->Readout().firstSeconds-
                review.Coverage.FirstClockSeconds)>1.0e-7 ||
       std::abs(session->Readout().lastSeconds-
                review.Coverage.LastClockSeconds)>1.0e-7)return nullptr;
    return session;
}

} // namespace latebrake::studio
