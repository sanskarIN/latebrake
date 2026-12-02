#include "Vehicles/FourCornerVisualMotion.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>

namespace
{
void Check(bool ok, const char* message)
{
    if (!ok)
    {
        std::cerr << "FourCornerVisualMotion: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}
bool Near(double a, double b, double tolerance = 1e-9)
{
    return std::abs(a - b) <= tolerance;
}
latebrake::FourCornerVisualSample Uniform(double dt, double steer,
    double forward, double right = 0.0)
{
    latebrake::FourCornerVisualSample sample{dt, steer, {}};
    sample.Velocities.fill({forward, right});
    return sample;
}
}

int main()
{
    using namespace latebrake;
    FourCornerVisualMotion motion;
    const double quarterSpeed = VisualWheelRadiusCm * VisualWheelPi / 0.2;
    Check(motion.Advance(Uniform(0.1, 0.0, quarterSpeed)), "straight travel accepted");
    for (const auto& pose : motion.Current())
        Check(Near(pose.RollDegrees, 90.0) && pose.SteerDegrees == 0.0,
            "all four straight wheel phases match measured distance");
    Check(motion.Advance(Uniform(0.1, 0.0, -quarterSpeed)), "reverse accepted");
    for (const auto& pose : motion.Current())
        Check(Near(pose.RollDegrees, 0.0), "reverse cancels forward roll");

    for (int i = 1; i <= 10000; ++i)
    {
        const double input = i / 10000.0;
        const auto right = VisualAckermannTargets(input);
        const auto left = VisualAckermannTargets(-input);
        Check(right[1] > right[0] && right[0] > 0.0 && right[1] <= 30.0 + 1e-12,
            "inside front wheel turns more than outside wheel");
        Check(Near(right[0], -left[1]) && Near(right[1], -left[0]), "left-right mirror");
        Check(right[2] == 0.0 && right[3] == 0.0 && left[2] == 0.0 && left[3] == 0.0,
            "rear axle does not steer");
        const double radians = VisualWheelPi / 180.0;
        const double radiusDifference = VisualWheelbaseCm *
            (1.0 / std::tan(right[0] * radians) - 1.0 / std::tan(right[1] * radians));
        Check(Near(radiusDifference, VisualTrackWidthCm, 1e-6),
            "both front angles agree with one turn center");
    }

    motion.Reset();
    auto corners = Uniform(0.1, 0.0, 0.0);
    corners.Velocities = {{{100.0, 0.0}, {200.0, 0.0}, {-300.0, 0.0}, {0.0, 1000.0}}};
    Check(motion.Advance(corners), "distinct point velocities admitted");
    Check(motion.Current()[0].RollDegrees > 0.0 &&
        motion.Current()[1].RollDegrees > motion.Current()[0].RollDegrees &&
        motion.Current()[2].RollDegrees < 0.0 && motion.Current()[3].RollDegrees == 0.0,
        "independent corner rotation; lateral rear slide adds no roll");

    FourCornerVisualMotion lowRate, highRate;
    for (int i = 0; i < 30; ++i) Check(lowRate.Advance(Uniform(1.0/30, 1.0, 0.0)), "30 Hz");
    for (int i = 0; i < 144; ++i) Check(highRate.Advance(Uniform(1.0/144, 1.0, 0.0)), "144 Hz");
    for (std::size_t i = 0; i < VisualCornerCount; ++i)
    {
        Check(Near(lowRate.Current()[i].SteerDegrees, highRate.Current()[i].SteerDegrees),
            "steering response independent of frame rate");
        Check(lowRate.Current()[i].RollDegrees == 0.0, "parking steering does not spin wheels");
    }
    Check(lowRate.Current()[1].SteerDegrees > lowRate.Current()[0].SteerDegrees,
        "inside steering difference survives smoothing");

    const auto before = motion.Current();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    for (double bad : {nan, inf, -inf, 20001.0})
    {
        for (std::size_t slot = 0; slot < VisualCornerCount; ++slot)
        {
            auto invalid = Uniform(0.1, 1.0, 200.0);
            invalid.Velocities[slot].Forward = bad;
            Check(!motion.Advance(invalid), "invalid corner rejects full transaction");
            for (std::size_t i = 0; i < VisualCornerCount; ++i)
                Check(motion.Current()[i].RollDegrees == before[i].RollDegrees &&
                    motion.Current()[i].SteerDegrees == 0.0, "rejected frame freezes every phase");
            invalid = Uniform(0.1, 1.0, 200.0);
            invalid.Velocities[slot].Right = bad;
            Check(!motion.Advance(invalid), "invalid lateral point velocity rejects frame");
        }
    }
    for (double dt : {nan, inf, 0.0, -0.1, 0.251})
        Check(!motion.Advance(Uniform(dt, 0.0, 100.0)), "invalid frame duration rejected");
    for (double steer : {nan, inf, -1.01, 1.01})
        Check(!motion.Advance(Uniform(0.1, steer, 100.0)), "invalid steering rejected");
    motion.Suspend();
    for (std::size_t i = 0; i < VisualCornerCount; ++i)
        Check(motion.Current()[i].RollDegrees == before[i].RollDegrees, "pause preserves independent phases");
    motion.Reset();
    for (const auto& pose : motion.Current())
        Check(pose.RollDegrees == 0.0 && pose.SteerDegrees == 0.0, "restart clears every wheel");

    std::mt19937 rng(641);
    std::uniform_real_distribution<double> speed(-10000.0, 10000.0);
    std::uniform_real_distribution<double> steer(-1.0, 1.0);
    std::uniform_real_distribution<double> dt(1.0/240, 0.1);
    for (int frame = 0; frame < 100000; ++frame)
    {
        auto sample = Uniform(dt(rng), steer(rng), 0.0);
        for (auto& v : sample.Velocities) v = {speed(rng), speed(rng)};
        Check(motion.Advance(sample), "bounded randomized observation accepted");
        for (std::size_t i = 0; i < VisualCornerCount; ++i)
        {
            const auto& p = motion.Current()[i];
            Check(std::isfinite(p.RollDegrees) && std::abs(p.RollDegrees) <= 180.0,
                "long-run phase remains finite and wrapped");
            Check(std::isfinite(p.SteerDegrees) && std::abs(p.SteerDegrees) <= 30.0 + 1e-12,
                "long-run steering stays bounded");
            if (i >= 2) Check(p.SteerDegrees == 0.0, "rear never steers");
        }
    }
    std::cout << "FourCornerVisualMotion passed: 10000 steering pairs, 100000 randomized frames\n";
}
