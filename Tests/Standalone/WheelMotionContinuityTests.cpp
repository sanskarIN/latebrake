#include "Vehicles/WheelMotionContinuity.h"
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>

using namespace latebrake;
namespace
{
void Check(bool condition, const char* message)
{
    if (!condition) { std::cerr << "WheelMotionContinuity: " << message << '\n'; std::exit(1); }
}
std::array<WheelMotionPoint, WheelMotionPointCount> Points(double distance, double speed)
{
    return {{{distance, -94, -22, speed},
             {distance, 94, -22, speed},
             {distance - 244, -94, -22, speed},
             {distance - 244, 94, -22, speed}}};
}
}

int main()
{
    WheelMotionContinuity tracker;
    auto points = Points(122, 1000);
    Check(!tracker.HasWitness(), "default witness empty");
    Check(tracker.Observe(0.01, points) && tracker.HasWitness(), "first complete sample seeds");
    for (int n = 0; n < 10000; ++n)
    {
        for (auto& point : points) point.X += 10.0;
        Check(tracker.Observe(0.01, points), "consistent 10m/s movement accepted");
    }
    const auto last = points;
    points[2].X += 60.0;
    Check(!tracker.Observe(0.01, points) && !tracker.HasWitness(),
        "one impossible wheel jump revokes all witnesses");
    Check(tracker.Observe(0.01, last), "fresh complete observation reseeds after discontinuity");
    auto moving = last;
    for (auto& p : moving) { p.X += 10.0; p.Z += 4.0; }
    Check(tracker.Observe(0.01, moving), "3D motion within physical envelope accepted");
    tracker.Reset();
    Check(!tracker.HasWitness(), "manual recovery clears continuity history");
    Check(tracker.Observe(0.001, Points(122, 0)), "stationary re-admission");
    Check(!tracker.Observe(0.001, Points(200, 0)), "zero-speed teleport rejected");

    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    for (double bad : {nan, inf, -inf, -0.01, 0.0, 0.251})
    {
        Check(!tracker.Observe(bad, Points(0, 0)) && !tracker.HasWitness(),
            "bad time cannot carry witness");
    }
    for (double bad : {nan, inf, -inf})
    {
        for (int index = 0; index < 4; ++index)
        {
            auto p = Points(0, 0); p[index].X = bad;
            Check(!tracker.Observe(0.01, p) && !tracker.HasWitness(), "invalid X rejected");
            p = Points(0, 0); p[index].Y = bad;
            Check(!tracker.Observe(0.01, p) && !tracker.HasWitness(), "invalid Y rejected");
            p = Points(0, 0); p[index].Z = bad;
            Check(!tracker.Observe(0.01, p) && !tracker.HasWitness(), "invalid Z rejected");
            p = Points(0, 0); p[index].SpeedCmPerSecond = bad;
            Check(!tracker.Observe(0.01, p) && !tracker.HasWitness(), "invalid speed rejected");
        }
    }
    for (double bad : {-1, 20001})
        Check(!tracker.Observe(0.01, Points(0, bad)), "unphysical speed rejected");

    // Near extremely large but finite coordinates the subtraction may
    // overflow; fail closed instead of silently retaining stale history.
    auto enormous = Points(0, 0);
    for (auto& p : enormous) p.X = 1e308;
    Check(tracker.Observe(0.01, enormous), "finite origin seeds");
    for (auto& p : enormous) p.X = -1e308;
    Check(!tracker.Observe(0.01, enormous), "nonfinite displacement rejected");

    std::mt19937_64 rng(0x4C425749544E4553ULL);
    std::uniform_real_distribution<double> dt(1.0/240, 0.2);
    std::uniform_real_distribution<double> speed(0, 19000);
    std::uniform_real_distribution<double> direction(-1, 1);
    tracker.Reset();
    points = Points(0, 0);
    Check(tracker.Observe(0.01, points), "stress fixture seeded");
    for (int n = 0; n < 100000; ++n)
    {
        const double seconds = dt(rng);
        for (auto& p : points)
        {
            const double v = speed(rng);
            p.X += direction(rng) * v * seconds * 0.4;
            p.Y += direction(rng) * v * seconds * 0.4;
            p.Z += direction(rng) * v * seconds * 0.4;
            p.SpeedCmPerSecond = v;
        }
        Check(tracker.Observe(seconds, points), "100k bounded independent corner frames");
    }
    std::cout << "WheelMotionContinuity passed: 100000 randomized frames and invalid/teleport cases\n";
}
