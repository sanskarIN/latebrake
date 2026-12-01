#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioCamera.h"
#include <cassert>
#include <limits>
using namespace latebrake::studio;
int main() {
    auto timeline=fixture::MakeTimeline(100);
    const auto first=timeline.Evaluate(1.0);
    const auto second=timeline.Evaluate(1.05);
    assert(ValidObservation(first));
    CameraSmoother smoother;
    for(int shot=0;shot<=static_cast<int>(CameraShot::TracksideSuggestion);++shot) {
        CameraRequest request{&first,0,static_cast<CameraShot>(shot),1.0,0.05,true,false};
        auto proposal=PlanCamera(request);
        assert(ValidCameraPose(proposal));
        assert(proposal.actor==100);
        assert(!proposal.nativeCameraInstalled);
        assert(!proposal.collisionAvoidanceVerified);
        assert(!proposal.sceneMutationIssued);
        assert(proposal.horizontalFovDegrees>=50.0);
        assert(smoother.Observe(proposal).valid);
        request.observation=&second;
        auto moved=PlanCamera(request);
        assert(ValidCameraPose(moved));
        assert(smoother.Observe(moved).valid);
    }
    CameraRequest request{&first,0,CameraShot::Chase,0.0,0.05,false,false};
    assert(!PlanCamera(request).valid);
    request.userAllowedCameraPreview=true;
    request.simulatedCameraInstalled=true;
    assert(!PlanCamera(request).valid);
    request.simulatedCameraInstalled=false;
    request.focusSlot=6;
    assert(!PlanCamera(request).valid);
    request.focusSlot=0;
    request.orbitPhaseRadians=std::numeric_limits<double>::quiet_NaN();
    assert(!PlanCamera(request).valid);
    CameraSettings settings;
    settings.allowNativeCameraMutation=true;
    assert(!ValidCameraSettings(settings));
    assert(!PlanCamera({&first,0,CameraShot::Chase,0.0,0.05,true,false},settings).valid);
    settings.allowNativeCameraMutation=false;
    settings.maximumFovDegrees=40.0;
    assert(!ValidCameraSettings(settings));
    auto pose=PlanCamera({&first,0,CameraShot::Chase,0.0,0.05,true,false});
    pose.sceneMutationIssued=true;
    assert(!ValidCameraPose(pose));
    smoother.Reset();
    assert(!smoother.Last().valid);
}
