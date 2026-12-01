#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
namespace latebrake {
struct PhysicalReplayCarSample final {
    std::uint64_t Actor=0;
    double WorldXcm=0,WorldYcm=0,WorldZcm=0;
    double VelocityXcmps=0,VelocityYcmps=0,VelocityZcmps=0;
    double HeadingRadians=0,SteeringNormalized=0,ThrottleNormalized=0;
    double BrakeNormalized=0,RoadContactConfidence=1;
    bool ActualChaosBodyObserved=false,OriginalRoadPhysicalContact=false;
    bool EngineClockRunning=false;
};
struct PhysicalReplayFrame final {
    std::uint64_t Session=0,SessionRevision=0,SourceFrame=0;
    double ActiveClockSeconds=0,SourceDeltaSeconds=0;
    std::array<PhysicalReplayCarSample,6> Cars{};
    bool AllSixEngineActorsObserved=false,SourceOnly=true;
};
struct FleetReplayCoverage final {
    bool Frozen=false;
    std::size_t RetainedFrames=0;
    double FirstClockSeconds=0,LastClockSeconds=0;
};
struct FleetReplayReview final {
    bool Valid=false;
    std::uint64_t Attempt=0;
    FleetReplayCoverage Coverage{};
};
class FleetReplayCapture final {
public:
    std::vector<PhysicalReplayFrame> testFrames{};
    bool testFrozen=false;
    FleetReplayReview FrozenReview() const noexcept {
        FleetReplayReview review;
        review.Valid=testFrozen&&testFrames.size()>=2;
        review.Attempt=testFrames.empty()?0:testFrames.front().Session;
        review.Coverage.Frozen=testFrozen;
        review.Coverage.RetainedFrames=testFrames.size();
        if(!testFrames.empty()) {
            review.Coverage.FirstClockSeconds=testFrames.front().ActiveClockSeconds;
            review.Coverage.LastClockSeconds=testFrames.back().ActiveClockSeconds;
        }
        return review;
    }
    bool TryReadFrozenFrame(std::size_t index,PhysicalReplayFrame& out) const noexcept {
        if(!testFrozen||index>=testFrames.size())return false;
        out=testFrames[index];
        return true;
    }
};
}
