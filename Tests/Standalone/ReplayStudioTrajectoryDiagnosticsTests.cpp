#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioTrajectoryDiagnostics.h"
#include <cassert>
#include <cmath>
#include <limits>
#include <random>

using namespace latebrake::studio;
int main() {
    auto empty=Timeline{};
    assert(!DiagnoseTrajectory(empty).valid);
    auto timeline=fixture::MakeTimeline(120);
    auto report=DiagnoseTrajectory(timeline);
    assert(report.valid);
    assert(ValidateTrajectoryReport(report));
    assert(report.frames==120);
    assert(report.allCarsSufficient);
    assert(report.findings==0);
    for(const auto& car:report.cars){
        assert(car.valid);
        assert(car.validForFurtherInterpretation);
        assert(car.intervals==119);
        assert(car.meanResidualCm<1.0e-8);
        assert(car.maximumResidualCm<1.0e-8);
        assert(car.observedSeconds>5.0);
    }
    TrajectoryPolicy strict;
    strict.minimumSupportedIntervals=200;
    auto limited=DiagnoseTrajectory(timeline,strict);
    assert(ValidateTrajectoryReport(limited));
    assert(!limited.allCarsSufficient);
    auto shortTimeline=fixture::MakeTimeline(3);
    auto shortReport=DiagnoseTrajectory(shortTimeline);
    assert(shortReport.valid);
    assert(!shortReport.allCarsSufficient);
    auto bad=TrajectoryPolicy{};
    bad.residualToleranceCm=std::numeric_limits<double>::quiet_NaN();
    assert(!DiagnoseTrajectory(timeline,bad).valid);
    bad={};bad.minimumSupportedIntervals=MaximumSamples;
    assert(!DiagnoseTrajectory(timeline,bad).valid);
    Timeline motion;
    for(int i=1;i<=80;++i){
        auto frame=fixture::MakeFrame(i,i*0.05);
        if(i>=40) {
            frame.cars[0].position.y=static_cast<double>(i-39)*0.5;
            frame.cars[0].velocity.y=0.0;
            frame.cars[0].roadConfidence=0.85;
        }
        assert(motion.Record(frame).accepted);
    }
    auto changed=DiagnoseTrajectory(motion);
    assert(ValidateTrajectoryReport(changed));
    assert(changed.cars[0].lowConfidenceIntervals>0);
    assert(!changed.cars[0].validForFurtherInterpretation);
    assert(changed.findings>0);
    assert(!changed.allCarsSufficient);
    assert(changed.cars[1].validForFurtherInterpretation);
    for(std::size_t i=0;i<changed.findings;++i) {
        const auto& finding=*changed.At(i);
        assert(finding.slot==0);
        assert(finding.firstSourceFrame<finding.lastSourceFrame);
        assert(!finding.provenPhysicalIncident);
        assert(!finding.changesPhysics);
        assert(TrajectoryConcernName(finding.concern)[0]!='\0');
    }
    auto forged=report;
    forged.officialIncidentVerdicts=true;
    assert(!ValidateTrajectoryReport(forged));
    forged=report;forged.cars[0].maximumResidualCm=-1.0;
    assert(!ValidateTrajectoryReport(forged));
    std::mt19937 gen(12345);
    for(int i=0;i<100;++i){
        TrajectoryPolicy policy;
        policy.residualToleranceCm=5.0+static_cast<double>(gen()%296);
        policy.minimumSupportedIntervals=1+gen()%300;
        policy.minimumRoadConfidence=0.80+static_cast<double>(gen()%21)/100.0;
        if(!policy.Valid())continue;
        const auto value=DiagnoseTrajectory(timeline,policy);
        assert(value.valid);
        assert(ValidateTrajectoryReport(value));
    }
}
