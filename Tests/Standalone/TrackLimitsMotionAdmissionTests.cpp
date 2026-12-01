#include "Track/TrackLimitsMotionAdmission.h"
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {
using namespace latebrake;
void Require(bool ok,const char* why) {
    if(!ok){std::cerr<<"track motion: "<<why<<'\n';std::exit(EXIT_FAILURE);}
}
TrackLimitsMotionSample Sample() {
    return {{0.0,-1300.0},0.0,36.0,0.0,0.05,
        {ChassisContactStatus::Full,4,100,true}};
}
void ConsecutiveTrueSourceMotion() {
    TrackLimitsMotionAdmission admission;
    auto first=Sample();
    auto a=admission.Observe(first,0.05);
    Require(a.Status==TrackLimitsMotionStatus::Baseline &&
        !a.Accepted(),"first frame alone has no velocity evidence");
    first.Position.X+=50.0;
    a=admission.Observe(first,0.10);
    Require(a.Status==TrackLimitsMotionStatus::Accepted &&
        a.Accepted() && std::abs(a.DisplacementCm-50.0)<1e-9 &&
        std::abs(a.MovingSpeedKmH-36.0)<1e-9,
        "real position and reported speed are consistent");
    first.Position.X+=25;
    a=admission.Observe(first,0.15);
    Require(a.Accepted() && std::abs(a.MovingSpeedKmH-18.0)<1e-9,
        "position-derived lower speed cannot create false moving violations");
}
void ClockAndPositionDiscontinuities() {
    TrackLimitsMotionAdmission admission;
    auto sample=Sample();
    Require(!admission.Observe(sample,0.05).Accepted(),"baseline");
    sample.Position.X+=50;
    auto a=admission.Observe(sample,0.20);
    Require(a.Status==TrackLimitsMotionStatus::Discontinuous,
        "missing clock source cannot bridge motion");
    sample.Position.X+=50;
    a=admission.Observe(sample,0.25);
    Require(a.Accepted(),"rebase after interrupted clock without retroactive exposure");
    sample.Position.X+=4000;
    a=admission.Observe(sample,0.30);
    Require(a.Status==TrackLimitsMotionStatus::Discontinuous,
        "teleport is never admitted as driving");
    sample.Position.X-=3950;
    a=admission.Observe(sample,0.35);
    Require(a.Status==TrackLimitsMotionStatus::Discontinuous,
        "return from teleport requires a new baseline");
}
void ContactAndMalformedSamples() {
    TrackLimitsMotionAdmission admission;
    auto sample=Sample();
    sample.Ground={ChassisContactStatus::Airborne,0,0,true};
    Require(admission.Observe(sample,0.05).Status==
        TrackLimitsMotionStatus::Invalid,"airborne is not contact evidence");
    sample=Sample();
    sample.HeadingDegrees=std::numeric_limits<double>::quiet_NaN();
    Require(admission.Observe(sample,0.10).Status==
        TrackLimitsMotionStatus::Invalid,"nonfinite heading rejected");
    sample=Sample();
    sample.Ground={ChassisContactStatus::Partial,3,75,true};
    Require(admission.Observe(sample,0.15).Status==
        TrackLimitsMotionStatus::Baseline,"three genuine accepted probes eligible");
    sample.Position.X+=50;
    Require(admission.Observe(sample,0.20).Accepted(),
        "three supported probe state permits grounded motion");
    sample.Ground={ChassisContactStatus::Partial,2,45,true};
    Require(admission.Observe(sample,0.25).Status==
        TrackLimitsMotionStatus::Invalid,"two probes insufficient");
}
void WrappedYawAndHitches() {
    TrackLimitsMotionAdmission admission;
    auto sample=Sample();
    sample.HeadingDegrees=179;
    Require(admission.Observe(sample,0.05).Status==
        TrackLimitsMotionStatus::Baseline,"angular baseline");
    sample.Position.X+=50;
    sample.HeadingDegrees=-179;
    Require(admission.Observe(sample,0.10).Accepted(),
        "crossing plus-minus 180 degrees is a two-degree turn");
    sample.Position.X+=50;
    sample.DeltaSeconds=0.5;
    Require(admission.Observe(sample,0.60).Status==
        TrackLimitsMotionStatus::Invalid,"hitches must not accumulate exposure");
}
void YawJumpAndDuplicateClockFailClosed() {
    TrackLimitsMotionAdmission admission;
    auto sample=Sample();
    Require(admission.Observe(sample,0.05).Status==
        TrackLimitsMotionStatus::Baseline,"starting observation");
    sample.Position.X+=50;
    sample.HeadingDegrees=140;
    Require(admission.Observe(sample,0.10).Status==
        TrackLimitsMotionStatus::Discontinuous,
        "large source yaw cannot masquerade as continuous driving");
    sample.Position.X+=50;
    sample.HeadingDegrees=141;
    Require(admission.Observe(sample,0.15).Accepted(),
        "after yaw reset, new sampled physical interval can be reviewed");
    sample.Position.X+=50;
    Require(admission.Observe(sample,0.15).Status==
        TrackLimitsMotionStatus::Discontinuous,
        "identical repeated clock cannot accrue exposure again");
    sample.Position.X+=50;
    Require(admission.Observe(sample,0.20).Accepted(),
        "source recovery never joins the discontinuous pair");
}
void SensorBoundsAndRoadFootprintPolicy() {
    const auto ground=Sample().Ground;
    Require(HasTrackLimitsGroundEvidence(ground),
        "four grounded probes qualify as supported source evidence");
    Require(HasTrackLimitsGroundEvidence(
        {ChassisContactStatus::Partial,3,75,true}),
        "three qualified ground probes retain reduced supported contact");
    const std::array<ChassisContactReadout,4> invalidGround{{
        {ChassisContactStatus::Airborne,0,0,true},
        {ChassisContactStatus::Partial,2,45,true},
        {ChassisContactStatus::Full,4,75,true},
        {ChassisContactStatus::Full,4,100,false}
    }};
    for(const auto& g:invalidGround) {
        Require(!HasTrackLimitsGroundEvidence(g),
            "unsupported, contradictory, or stale contact never qualifies");
    }
    for(int field=0;field<6;++field) {
        TrackLimitsMotionAdmission observer;
        auto sample=Sample();
        switch(field) {
        case 0:sample.DeltaSeconds=0;break;
        case 1:sample.DeltaSeconds=0.11;break;
        case 2:sample.PlanarSpeedKmH=-1;break;
        case 3:sample.PlanarSpeedKmH=361;break;
        case 4:sample.VerticalSpeedCmPerSecond=251;break;
        default:sample.Position.X=std::numeric_limits<double>::infinity();break;
        }
        Require(observer.Observe(sample,0.1).Status==
            TrackLimitsMotionStatus::Invalid,
            "source interval, unsupported speed or corrupt coordinate rejected");
    }
}
}
int main() {
    ConsecutiveTrueSourceMotion();
    ClockAndPositionDiscontinuities();
    ContactAndMalformedSamples();
    WrappedYawAndHitches();
    YawJumpAndDuplicateClockFailClosed();
    SensorBoundsAndRoadFootprintPolicy();
    std::cout<<"Source-only track motion continuity tests passed\n";
}
