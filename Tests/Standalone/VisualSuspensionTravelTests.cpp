#include "Vehicles/FourCornerVisualMotion.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>

namespace
{
void Check(bool valid, const char* message)
{
    if (!valid)
    {
        std::cerr << "VisualSuspensionTravel: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

bool Near(double a, double b, double tolerance = 1e-10)
{
    return std::abs(a - b) <= tolerance;
}

latebrake::VisualSuspensionProbe Ground(double distance, double normal = 1.0)
{
    return {latebrake::VisualSuspensionObservation::Ground, distance, normal};
}
}

int main()
{
    using namespace latebrake;
    static_assert(VisualSuspensionRadiusCm == VisualWheelRadiusCm);
    static_assert(VisualSuspensionNominalMount(0).X == VisualWheelbaseCm / 2);
    static_assert(VisualSuspensionNominalMount(1).Y == VisualTrackWidthCm / 2);
    static_assert(VisualSuspensionNominalMount(2).X == -VisualWheelbaseCm / 2);
    static_assert(VisualSuspensionNominalMount(2).Y == -VisualTrackWidthCm / 2);
    static_assert(VisualSuspensionNominalMount(3).Z == -22.0);
    const auto flat = Ground(VisualSuspensionNeutralDistanceCm);
    const auto bump = Ground(VisualSuspensionNeutralDistanceCm - 6.0);
    const auto dip = Ground(VisualSuspensionNeutralDistanceCm + 5.0);
    const VisualSuspensionProbe air{VisualSuspensionObservation::Airborne};
    Check(ResolveVisualSuspensionTarget(flat).Valid &&
        ResolveVisualSuspensionTarget(flat).OffsetCm == 0.0, "flat neutral clearance");
    Check(ResolveVisualSuspensionTarget(bump).OffsetCm == 6.0, "bump compresses wheel");
    Check(ResolveVisualSuspensionTarget(dip).OffsetCm == -5.0, "dip extends wheel");
    Check(ResolveVisualSuspensionTarget(air).OffsetCm == VisualSuspensionMinCm,
        "no hit reaches bounded droop");
    Check(ResolveVisualSuspensionTarget(Ground(0)).OffsetCm == VisualSuspensionMaxCm,
        "close ground reaches bounded bump stop");
    Check(ResolveVisualSuspensionTarget(Ground(66)).OffsetCm == VisualSuspensionMinCm,
        "far ground reaches bounded droop stop");
    for (int n = 650; n <= 1000; ++n)
    {
        const double normal = n / 1000.0;
        const double distance = VisualSuspensionProbeAboveCm + VisualSuspensionRadiusCm / normal;
        Check(Near(ResolveVisualSuspensionTarget(Ground(distance, normal)).OffsetCm, 0.0),
            "inclined plane neutral distance compensates for slope");
    }
    const auto nan = std::numeric_limits<double>::quiet_NaN();
    const auto inf = std::numeric_limits<double>::infinity();
    for (const auto& bad : {VisualSuspensionProbe{}, Ground(nan), Ground(inf),
        Ground(-0.01), Ground(66.01), Ground(45, nan), Ground(45, inf),
        Ground(45, 0.6499), Ground(45, -1), Ground(45, 1.01),
        VisualSuspensionProbe{static_cast<VisualSuspensionObservation>(99), 45, 1}})
    {
        Check(!ResolveVisualSuspensionTarget(bad).Valid, "invalid observation rejected");
        Check(AdvanceVisualSuspension(3.0, 0.1, bad) == 3.0,
            "invalid observation does not invent wheel travel");
    }
    for (double dt : {nan, inf, -inf, 0.0, -0.1, 0.251})
        Check(AdvanceVisualSuspension(3.0, dt, bump) == 3.0, "invalid frame freezes travel");
    Check(std::isfinite(AdvanceVisualSuspension(nan, 0.1, flat)), "invalid prior state sanitized");
    for (double initial : {-9.0, -5.0, 0.0, 4.0, 7.0})
        for (const auto& probe : {flat, bump, dip, air})
        {
            const double target = ResolveVisualSuspensionTarget(probe).OffsetCm;
            double expected = AdvanceVisualSuspension(initial, 0.25, probe);
            for (int rate : {30, 60, 120, 144, 240})
            {
                double split = initial;
                for (int n = 0; n < rate; ++n)
                    split = AdvanceVisualSuspension(split, 0.25 / rate, probe);
                Check(Near(split, expected), "fixed-target response is independent of timestep");
                Check(split >= std::min(initial, target) && split <= std::max(initial, target),
                    "exponential response never overshoots");
            }
        }
    FourCornerVisualMotion motion, baseline;
    FourCornerVisualSample frame{1.0/60.0, 0.8, {}};
    frame.Velocities.fill({1000.0, 100.0});
    frame.Suspension = {bump, flat, dip, air};
    auto noSuspension = frame;
    noSuspension.Suspension = {};
    for (int n = 0; n < 240; ++n)
    {
        Check(motion.Advance(frame) && baseline.Advance(noSuspension), "four corners admitted");
        for (std::size_t i = 0; i < VisualCornerCount; ++i)
        {
            const auto& actual = motion.Current()[i];
            const auto& original = baseline.Current()[i];
            Check(actual.RollDegrees == original.RollDegrees &&
                actual.SteerDegrees == original.SteerDegrees, "suspension cannot affect spin or steering policy");
        }
    }
    Check(Near(motion.Current()[0].SuspensionOffsetCm, 6.0) &&
        motion.Current()[1].SuspensionOffsetCm == 0.0 &&
        Near(motion.Current()[2].SuspensionOffsetCm, -5.0) &&
        Near(motion.Current()[3].SuspensionOffsetCm, -9.0), "four independent stable targets");
    const auto beforePause = motion.Current();
    motion.Suspend();
    for (std::size_t i = 0; i < VisualCornerCount; ++i)
        Check(motion.Current()[i].SuspensionOffsetCm == beforePause[i].SuspensionOffsetCm &&
            motion.Current()[i].RollDegrees == beforePause[i].RollDegrees &&
            motion.Current()[i].SteerDegrees == 0.0, "pause freezes travel and wheel phase");
    frame.DeltaSeconds = 0.251;
    frame.Suspension.fill(flat);
    Check(!motion.Advance(frame), "hitch rejected");
    for (std::size_t i = 0; i < VisualCornerCount; ++i)
        Check(motion.Current()[i].SuspensionOffsetCm == beforePause[i].SuspensionOffsetCm,
            "hitch does not integrate travel");
    motion.Reset();
    for (const auto& pose : motion.Current())
        Check(pose.SuspensionOffsetCm == 0.0 && pose.RollDegrees == 0.0 && pose.SteerDegrees == 0.0,
            "restart/recovery clears every visual pose");
    std::mt19937 rng(12026);
    std::uniform_real_distribution<double> dt(1.0/240, 0.25);
    std::uniform_real_distribution<double> distance(-20, 100);
    std::uniform_real_distribution<double> normal(-1, 1.1);
    std::uniform_real_distribution<double> speed(-10000, 10000);
    std::uniform_real_distribution<double> steer(-1, 1);
    std::uniform_int_distribution<int> kind(0, 2);
    for (int n = 0; n < 100000; ++n)
    {
        frame.DeltaSeconds = dt(rng);
        frame.SteeringInput = steer(rng);
        for (auto& v : frame.Velocities) v = {speed(rng), speed(rng)};
        for (auto& p : frame.Suspension)
            p = {static_cast<VisualSuspensionObservation>(kind(rng)), distance(rng), normal(rng)};
        const auto prior = motion.Current();
        Check(motion.Advance(frame), "bad optional suspension observations do not invalidate spin");
        for (std::size_t i = 0; i < VisualCornerCount; ++i)
        {
            const double pos = motion.Current()[i].SuspensionOffsetCm;
            Check(std::isfinite(pos) && pos >= VisualSuspensionMinCm && pos <= VisualSuspensionMaxCm,
                "random travel bounded and finite");
            const auto target = ResolveVisualSuspensionTarget(frame.Suspension[i]);
            if (!target.Valid)
                Check(pos == prior[i].SuspensionOffsetCm, "invalid corner freezes independently");
            else
                Check(pos >= std::min(target.OffsetCm, prior[i].SuspensionOffsetCm) &&
                    pos <= std::max(target.OffsetCm, prior[i].SuspensionOffsetCm), "random response monotonic");
        }
    }
    std::cout << "VisualSuspensionTravel passed: 100000 randomized four-corner frames\n";
}
