#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioStatistics.h"
#include <cassert>
#include <limits>
using namespace latebrake::studio;
int main() {
    StreamingMoments s;
    assert(s.Push(1.0));
    assert(s.Push(2.0));
    assert(s.Push(3.0));
    assert(!s.Push(std::numeric_limits<double>::infinity()));
    assert(s.count==3);
    assert(std::abs(s.mean-2.0)<1e-9);
    assert(std::abs(s.Variance()-1.0)<1e-9);
    const auto sample=fixture::MakeTimeline();
    auto stats=AnalyzeSession(sample);
    assert(stats.valid);
    assert(stats.acceptedFrames==100);
    assert(stats.cars[0].actor==100);
    assert(stats.cars[0].distanceMeters>4.9);
    assert(stats.cars[0].distanceMeters<5.0);
    assert(stats.cars[0].speedKmh.count==100);
    assert(std::abs(stats.cars[0].speedKmh.mean-3.6)<1e-6);
    assert(stats.cars[0].contributingSegments==99);
    assert(stats.cars[0].speedHistogram[0]==100);
    assert(!stats.grantsAwards&&!stats.changesRaceClock);
    auto filtered=AnalyzeSession(sample,{1.0,2.0},true);
    assert(filtered.valid);
    assert(filtered.acceptedFrames==21);
    assert(filtered.cars[0].distanceMeters>0.9);
    assert(!AnalyzeSession(sample,{2.0,1.0},true).valid);
    assert(CompareCars(stats.cars[0],filtered.cars[0]).valid);
    Timeline empty;
    assert(!AnalyzeSession(empty).valid);
    auto f=fixture::MakeFrame(1,0.05);
    for(auto& c:f.cars)c.throttle=0.8;
    Timeline t;
    assert(t.Record(f).accepted);
    f=fixture::MakeFrame(2,0.10);
    for(auto& c:f.cars)c.brake=0.9;
    assert(t.Record(f).accepted);
    const auto intervals=AnalyzeSession(t);
    assert(intervals.valid);
    assert(std::abs(intervals.cars[1].BrakeShare()-1.0)<1e-12);
    assert(std::abs(intervals.cars[1].ThrottleShare())<1e-12);
}
