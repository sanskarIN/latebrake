#include "ReplayStudioFixture.h"
#include "ReplayStudio/ReplayStudioTelemetry.h"
#include <cassert>
#include <limits>
using namespace latebrake::studio;
int main() {
    auto timeline=fixture::MakeTimeline(200);
    auto raw=BuildTelemetrySeries(timeline,0,TelemetryChannel::SpeedKmh);
    assert(raw.valid);
    assert(raw.sourceSamples==200);
    assert(raw.count<=120);
    assert(raw.downsampled);
    assert(raw.minimum>=0.0);
    assert(raw.maximum>=raw.minimum);
    assert(raw.points[0].sourceFrame==1);
    assert(raw.points[raw.count-1].sourceFrame==200);
    for(std::size_t i=1;i<raw.count;++i)
        assert(raw.points[i].seconds>raw.points[i-1].seconds);
    auto shortRange=BuildTelemetrySeries(timeline,1,TelemetryChannel::Throttle,
        {1.0,2.0},true);
    assert(shortRange.valid);
    assert(!shortRange.downsampled);
    assert(shortRange.count==21);
    auto overlay=BuildTelemetryOverlay(timeline,0,1,TelemetryChannel::SpeedKmh);
    assert(overlay.valid);
    assert(overlay.commonAxis.valid);
    assert(!overlay.officialGapInterpretation);
    assert(!BuildTelemetryOverlay(timeline,0,0,TelemetryChannel::SpeedKmh).valid);
    assert(!BuildTelemetrySeries(timeline,6,TelemetryChannel::SpeedKmh).valid);
    assert(!BuildTelemetrySeries(timeline,0,TelemetryChannel::SpeedKmh,
        {},false,3).valid);
    assert(!BuildTelemetrySeries(timeline,0,TelemetryChannel::SpeedKmh,
        {},false,121).valid);
    assert(ChooseAxis(0.0,100.0).valid);
    assert(ChooseAxis(5.0,5.0).valid);
    assert(!ChooseAxis(std::numeric_limits<double>::infinity(),5.0).valid);
    assert(!ChooseAxis(10.0,5.0).valid);
}
