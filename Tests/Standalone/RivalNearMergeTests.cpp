#include "AI/RivalNearMerge.h"
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>

namespace {
using namespace latebrake;
using Sample=RivalNearMergeObservation;
void Require(bool value,const char* label) {
    if(!value){std::cerr<<"near-merge: "<<label<<'\n';std::exit(EXIT_FAILURE);}
}
Sample Crossing() {return {150.0,300.0,0.0,-500.0,1800.0};}
void ValidCrossingAndSymmetry() {
    const auto positive=EvaluateRivalNearMerge(Crossing());
    Require(positive.Valid && positive.Brake,"real predicted merge");
    Require(std::abs(positive.FirstOverlapSeconds-0.25)<1e-10,
        "enter slab at measured lateral crossing");
    Require(std::abs(positive.LastOverlapSeconds-0.4)<1e-10,
        "bounded by prediction horizon");
    auto reflected=Crossing();
    reflected.LateralGapCm=-reflected.LateralGapCm;
    reflected.RelativeLateralCmPerSecond=-reflected.RelativeLateralCmPerSecond;
    const auto negative=EvaluateRivalNearMerge(reflected);
    Require(negative.Valid && negative.Brake,"mirror crossing is symmetric");
    Require(negative.FirstOverlapSeconds==positive.FirstOverlapSeconds &&
        negative.LastOverlapSeconds==positive.LastOverlapSeconds,
        "mirror has identical predicted time window");
}
void NoInventedHazards() {
    const std::array<Sample,9> cases{{
        {150,300,0,500,1800},      // moving outward
        {150,300,0,0,1800},        // stationary other lane
        {-1,300,0,-500,1800},      // player behind
        {150,300,0,-500,0},        // rival not moving forward
        {150,200,0,-500,1800},     // current lane is following policy
        {150,500,0,-500,1800},     // cannot reach slab in horizon
        {2501,300,0,-500,1800},    // too distant to claim merge
        {150,300,0,-500,-200},     // reverse rival
        {150,300,0,500,1800}       // opposite lateral motion
    }};
    for(const auto& x:cases) {
        const auto result=EvaluateRivalNearMerge(x);
        Require(result.Valid && !result.Brake,"outside valid merge area cannot brake");
        Require(result.FirstOverlapSeconds==0.0 &&
            result.LastOverlapSeconds==0.0,"no fake intersection window");
    }
}
void RejectMalformedObservations() {
    auto sample=Crossing();
    const double bads[]={std::numeric_limits<double>::quiet_NaN(),
        std::numeric_limits<double>::infinity(),
        -std::numeric_limits<double>::infinity()};
    for(double bad:bads)for(int field=0;field<5;++field) {
        auto changed=sample;
        switch(field) {
        case 0:changed.ForwardGapCm=bad;break;
        case 1:changed.LateralGapCm=bad;break;
        case 2:changed.RelativeForwardCmPerSecond=bad;break;
        case 3:changed.RelativeLateralCmPerSecond=bad;break;
        default:changed.RivalForwardCmPerSecond=bad;break;
        }
        auto decision=EvaluateRivalNearMerge(changed);
        Require(!decision.Valid && !decision.Brake,"reject nonfinite source");
    }
    sample.RelativeLateralCmPerSecond=30001;
    Require(!EvaluateRivalNearMerge(sample).Valid,"reject unbounded speed");
}
void PropertyCheckBoundedContact() {
    std::mt19937 generator(781231);
    std::uniform_real_distribution<double> lateral(-2600,2600);
    std::uniform_real_distribution<double> forward(-500,2800);
    std::uniform_real_distribution<double> speed(-4000,4000);
    for(int iteration=0;iteration<25000;++iteration) {
        const Sample sample{forward(generator),lateral(generator),
            speed(generator),speed(generator),std::abs(speed(generator))};
        const auto result=EvaluateRivalNearMerge(sample);
        Require(result.Valid,"finite observations under physical input bounds");
        if(!result.Brake)continue;
        Require(result.FirstOverlapSeconds>=0.0 &&
            result.FirstOverlapSeconds<=result.LastOverlapSeconds &&
            result.LastOverlapSeconds<=0.4+1e-12,
            "contact interval inside source horizon");
        const double middle=(result.FirstOverlapSeconds+
            result.LastOverlapSeconds)*0.5;
        const double x=sample.ForwardGapCm+
            sample.RelativeForwardCmPerSecond*middle;
        const double y=sample.LateralGapCm+
            sample.RelativeLateralCmPerSecond*middle;
        Require(x>=-1e-7 && x<=280.0+1e-7 &&
            std::abs(y)<=175.0+1e-7,
            "reported interval always intersects physical source slab");
    }
}
void BoundaryTimestampsAndForwardSlabs() {
    auto entering=Crossing();
    entering.LateralGapCm=375.0;
    const auto edge=EvaluateRivalNearMerge(entering);
    Require(edge.Valid && edge.Brake,"edge contact at horizon is conservative");
    Require(std::abs(edge.FirstOverlapSeconds-0.4)<1e-10 &&
        edge.LastOverlapSeconds>=edge.FirstOverlapSeconds,
        "contact begins exactly at the finite source horizon");
    entering.LateralGapCm=375.1;
    Require(!EvaluateRivalNearMerge(entering).Brake,
        "beyond the horizon is no longer a predicted collision");
    entering=Crossing();
    entering.ForwardGapCm=300;
    entering.RelativeForwardCmPerSecond=-1000;
    const auto longitudinal=EvaluateRivalNearMerge(entering);
    Require(longitudinal.Valid && longitudinal.Brake,
        "a forward gap closing before lateral overlap can threaten the lane");
    entering.RelativeForwardCmPerSecond=1000;
    Require(!EvaluateRivalNearMerge(entering).Brake,
        "diverging longitudinal gap cannot create a false merge");
    entering=Crossing();
    entering.LateralGapCm=225;
    const auto corridor=EvaluateRivalNearMerge(entering);
    Require(corridor.Brake &&
        corridor.FirstOverlapSeconds>=0.099999,
        "existing lane threshold is exclusive; adjacent inward crossing retained");
    entering.LateralGapCm=224.999;
    Require(!EvaluateRivalNearMerge(entering).Brake,
        "existing following authority must retain its own lane");
}
void ScrambledSourceCannotInventAWindow() {
    std::mt19937 generator(192133);
    std::uniform_real_distribution<double> coord(-5000,5000);
    std::uniform_real_distribution<double> change(-30000,30000);
    for(int n=0;n<18000;++n) {
        const Sample s{coord(generator),coord(generator),
            change(generator),change(generator),std::abs(change(generator))};
        const auto result=EvaluateRivalNearMerge(s);
        Require(result.Valid || !result.Brake,
            "invalid high source speed cannot authorize contact");
        if(!result.Valid || !result.Brake)continue;
        Require(result.LastOverlapSeconds>=result.FirstOverlapSeconds &&
            std::isfinite(result.LastOverlapSeconds) &&
            std::isfinite(result.FirstOverlapSeconds),
            "all accepted intersections have finite monotone timestamps");
        const auto mirrored=Sample{s.ForwardGapCm,-s.LateralGapCm,
            s.RelativeForwardCmPerSecond,-s.RelativeLateralCmPerSecond,
            s.RivalForwardCmPerSecond};
        const auto opposite=EvaluateRivalNearMerge(mirrored);
        Require(opposite.Valid && opposite.Brake &&
            std::abs(opposite.FirstOverlapSeconds-result.FirstOverlapSeconds)<1e-9 &&
            std::abs(opposite.LastOverlapSeconds-result.LastOverlapSeconds)<1e-9,
            "lateral sign symmetry cannot alter an observed collision window");
    }
}
}
int main() {
    ValidCrossingAndSymmetry();
    NoInventedHazards();
    RejectMalformedObservations();
    PropertyCheckBoundedContact();
    BoundaryTimestampsAndForwardSlabs();
    ScrambledSourceCannotInventAWindow();
    std::cout<<"RivalNearMerge bounded source-only collision courtesy checks passed\n";
}
