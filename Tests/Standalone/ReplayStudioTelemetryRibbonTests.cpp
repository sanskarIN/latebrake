#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioTelemetryRibbon.h"
#include <cassert>
#include <cmath>
#include <limits>
#include <random>

using namespace latebrake::studio;
int main(){
    Timeline timeline;
    assert(!BuildTelemetryRibbon(timeline).valid);
    for(int i=1;i<=200;++i)
        assert(timeline.Record(fixture::MakeFrame(i,i*0.05)).accepted);
    auto ribbon=BuildTelemetryRibbon(timeline);
    assert(ribbon.valid);
    assert(ValidateTelemetryRibbon(ribbon));
    assert(ribbon.bins>=19);
    assert(ribbon.qualifiedBins>0);
    assert(ribbon.configuredBinSeconds==0.5);
    std::size_t intervals=0;
    double seconds=0.0;
    for(std::size_t i=0;i<ribbon.bins;++i) {
        const auto& bin=*ribbon.At(i);
        if(!bin.valid)continue;
        intervals+=bin.contributingIntervals;
        seconds+=bin.observationSeconds;
        for(int slot=0;slot<6;++slot){
            const auto& row=bin.cars[static_cast<std::size_t>(slot)];
            assert(row.valid);
            assert(row.slot==slot);
            assert(row.intervals==bin.contributingIntervals);
            assert(row.observedSeconds>0.0);
            assert(std::abs(row.meanSpeedKmh-3.6)<1e-8);
            assert(std::abs(row.meanThrottle)<1e-8);
            assert(row.displacementMeters>0.0);
            assert(!row.officialLapTiming);
        }
    }
    assert(intervals==199);
    assert(std::abs(seconds-(timeline.Last()->activeSeconds-
        timeline.First()->activeSeconds))<1e-8);
    assert(!ribbon.givesTimePenalties&&!ribbon.modifiesLiveRace);
    assert(!ribbon.At(ribbon.bins));
    RibbonSettings tiny; tiny.binSeconds=0.05;
    assert(!BuildTelemetryRibbon(timeline,tiny).valid); // over 96 bins
    RibbonSettings broad; broad.binSeconds=2.0;
    auto broadRibbon=BuildTelemetryRibbon(timeline,broad);
    assert(ValidateTelemetryRibbon(broadRibbon));
    assert(broadRibbon.bins<ribbon.bins);
    RibbonSettings strict;strict.minimumIntervals=11;
    auto strictRibbon=BuildTelemetryRibbon(timeline,strict);
    assert(strictRibbon.valid);
    assert(ValidateTelemetryRibbon(strictRibbon));
    assert(strictRibbon.qualifiedBins<ribbon.qualifiedBins);
    RibbonSettings bad;bad.minimumRoadConfidence=std::numeric_limits<double>::quiet_NaN();
    assert(!BuildTelemetryRibbon(timeline,bad).valid);
    auto forged=ribbon;forged.readOnly=false;
    assert(!ValidateTelemetryRibbon(forged));
    forged=ribbon;
    for(auto& bin:forged.intervals)if(bin.valid){bin.claimsRacePlacement=true;break;}
    assert(!ValidateTelemetryRibbon(forged));
    std::mt19937 gen(2026);
    for(int trial=0;trial<100;++trial){
        RibbonSettings config;
        config.binSeconds=0.15+static_cast<double>(gen()%400)/100.0;
        config.minimumIntervals=1+gen()%15;
        auto tested=BuildTelemetryRibbon(timeline,config);
        assert(tested.valid);
        assert(ValidateTelemetryRibbon(tested));
        assert(tested.qualifiedBins<=tested.bins);
    }
}
