#include "AI/RivalHandlingBridge.h"

#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using latebrake::RivalHandlingBridge;
using latebrake::RivalHandlingSample;
using Result = latebrake::RivalHandlingTransition;

void Require(bool condition, const char* description)
{
    if (!condition)
    {
        std::cerr << "RivalHandlingBridge FAIL: " << description << '\n';
        std::exit(EXIT_FAILURE);
    }
}

RivalHandlingSample Sample(std::uint64_t frame, bool selected = true,
                           bool active = false, std::uint64_t actor = 42,
                           std::uint64_t revision = 4, double dt = 0.06)
{
    return {actor, revision, frame, dt, true, selected, active};
}
}

int main()
{
    RivalHandlingBridge bridge;
    for (unsigned frame = 1; frame <= 20; ++frame)
    {
        Require(bridge.Observe(Sample(frame, false)) == Result::KeepCurrent,
                "default Arcade leaves all steady-state ticks alone");
    }
    for (unsigned frame = 21; frame <= 23; ++frame)
    {
        Require(bridge.Observe(Sample(frame)) == Result::KeepCurrent,
                "a baseline plus two short observations cannot activate");
    }
    Require(bridge.Observe(Sample(24)) == Result::EnterSimulation,
            "same explicit local preset over .18s and three following frames");
    Require(bridge.Observe(Sample(25, true, true)) == Result::KeepCurrent,
            "observed applied preset must not reissue the switch");
    Require(bridge.Observe(Sample(26, false, true)) == Result::ReturnToArcade,
            "explicit Arcade selection returns immediately");
    Require(bridge.Observe(Sample(27, false, false)) == Result::KeepCurrent,
            "already Arcade never gets a gratuitous transition");

    bridge.Reset();
    auto frame = Sample(100);
    Require(bridge.Observe(frame) == Result::KeepCurrent, "verified baseline only");
    Require(bridge.Observe(Sample(101)) == Result::KeepCurrent, "first follow");
    Require(bridge.Observe(Sample(102)) == Result::KeepCurrent, "second follow");
    Require(bridge.Observe(Sample(102, false, true)) == Result::KeepCurrent,
            "duplicate cannot issue even an Arcade request");
    Require(bridge.Observe(Sample(101, false, true)) == Result::KeepCurrent,
            "regression does not lower the high watermark");
    Require(bridge.Observe(Sample(105)) == Result::KeepCurrent,
            "missing observation restarts rather than summing wall time");
    Require(bridge.Observe(Sample(106, true, false, 43)) == Result::KeepCurrent,
            "driver replacement cannot inherit the previous baseline");
    Require(bridge.Observe(Sample(107, true, false, 43)) == Result::KeepCurrent,
            "one interval after replacement is not enough");
    Require(bridge.Observe(Sample(108, true, false, 43, 5)) == Result::KeepCurrent,
            "actual placement revision clears confirmation again");
    for (unsigned sequence = 109; sequence <= 110; ++sequence)
    {
        Require(bridge.Observe(Sample(sequence, true, false, 43, 5)) == Result::KeepCurrent,
                "two intervals on new epoch cannot activate");
    }
    Require(bridge.Observe(Sample(111, true, false, 43, 5)) == Result::EnterSimulation,
            "new epoch can acquire using only its own observations");

    bridge.Reset();
    auto unavailable = Sample(200, false, true);
    unavailable.QualifiedLocalDriver = false;
    Require(bridge.Observe(unavailable) == Result::KeepCurrent,
            "unknown player cannot request a fallback mode");
    Require(bridge.Observe(Sample(201, false, true, 0)) == Result::KeepCurrent,
            "no driver identity cannot request fallback");
    Require(bridge.Observe(Sample(202, false, true, 43, 5, 0.1001)) == Result::KeepCurrent,
            "hitch frame cannot switch modes");
    Require(bridge.Observe(Sample(203, false, true, 43, 5, 0.0)) == Result::KeepCurrent,
            "zero time cannot switch modes");
    Require(bridge.Observe(Sample(204, false, true, 43, 5,
                std::numeric_limits<double>::quiet_NaN())) == Result::KeepCurrent,
            "invalid time cannot switch modes");
    Require(bridge.Observe(Sample(205, false, true, 43, 5, 0.1)) == Result::ReturnToArcade,
            "exact legal frame bound permits qualified explicit Arcade");

    bridge.Reset();
    Require(bridge.Observe(Sample(500)) == Result::KeepCurrent,
            "session reset permits valid new baseline without preserving prior time");
    for (unsigned sequence = 501; sequence <= 502; ++sequence)
    {
        Require(bridge.Observe(Sample(sequence, true, false, 42, 4, 0.1)) ==
                    Result::KeepCurrent,
                "elapsed threshold alone cannot activate in fewer than three intervals");
    }
    Require(bridge.Observe(Sample(503, true, false, 42, 4, 0.1)) ==
                Result::EnterSimulation,
            "bounded accepted frame duration plus minimum observation count");
    return EXIT_SUCCESS;
}
