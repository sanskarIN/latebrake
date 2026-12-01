#pragma once
#include "ReplayStudio/ReplayStudioTimeline.h"
#include <cassert>
#include <cmath>
#include <cstdint>

namespace fixture {
using namespace latebrake::studio;
inline Frame MakeFrame(std::uint64_t index, double seconds, double xBase=0.0) {
    Frame f{};
    f.attempt=17;
    f.revision=3;
    f.sourceFrame=index;
    f.activeSeconds=seconds;
    f.deltaSeconds=0.05;
    f.allSixActorsObserved=true;
    for(std::size_t slot=0;slot<CarCount;++slot) {
        auto& c=f.cars[slot];
        c.actor=100+slot;
        c.position={xBase+static_cast<double>(index)*5.0,
            static_cast<double>(slot)*400.0,0.0};
        c.velocity={100.0,0.0,0.0};
        c.headingRadians=0.0;
        c.roadConfidence=1.0;
        c.physicalBodyObserved=true;
        c.roadContactObserved=true;
        c.engineClockRunning=true;
    }
    return f;
}
inline Timeline MakeTimeline(int frames=100) {
    Timeline t;
    for(int i=0;i<frames;++i)
        assert(t.Record(MakeFrame(static_cast<std::uint64_t>(i+1),
            0.05*(i+1))).accepted);
    return t;
}
}
