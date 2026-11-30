#include "Track/TrackLimitsMotionAdmission.h"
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
}
int main() {
    ConsecutiveTrueSourceMotion();
    ClockAndPositionDiscontinuities();
    ContactAndMalformedSamples();
    WrappedYawAndHitches();
    std::cout<<"Source-only track motion continuity tests passed\n";
}
