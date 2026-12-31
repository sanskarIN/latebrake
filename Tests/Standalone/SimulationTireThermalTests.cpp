#include "Track/CircuitLayout.h"
#include "Vehicles/SimulationTireThermal.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;

void Check(bool value, const char* detail)
{
    if (!value)
    {
        std::cerr << "SimulationTireThermal FAIL: " << detail << '\n';
        std::exit(EXIT_FAILURE);
    }
}

SimulationTireThermalFrame Observe(SimulationSurfaceResponse& pavement, double dt = .05,
    double speed = 2400.0, double side = 610.0, double yaw = 5.0,
    unsigned mask = 15u, std::uint64_t epoch = 54u)
{
    SimulationSurfaceFrame s{};
    s.ContactEpoch = epoch;
    s.PlanarSpeedCmPerSecond = std::hypot(speed, side);
    s.Ground.DeltaSeconds = dt;
    s.Ground.PhysicsReady = true;
    for (unsigned i = 0; i < s.Points.size(); ++i)
    {
        const bool contact = (mask & (1u << i)) != 0u;
        s.Ground.Probes[i] = {contact, 45.0, .92};
        s.Points[i] = {contact, 0.0, SouthY};
    }
    return {dt, s.PlanarSpeedCmPerSecond, speed, side, yaw, 1300.0, epoch,
        pavement.Advance(s), 122.0};
}

bool NoWork(const SimulationTireAxleReadout& q)
{
    return q.EstimatedRollingWorkJoules == 0.0 && q.EstimatedScrubWorkJoules == 0.0;
}

void CertifiedContinuityAndYaw()
{
    SimulationSurfaceResponse pavement;
    SimulationTireThermal thermal;
    const auto first = thermal.Advance(Observe(pavement));
    Check(first.Valid && first.HasGroundGrip && first.Front.SupportingProbes == 2 &&
        first.Rear.SupportingProbes == 2 && NoWork(first.Front) && NoWork(first.Rear),
        "first observation does not invent a continuous contact interval");
    const auto second = thermal.Advance(Observe(pavement));
    const double expectedRolling = 1300.0 * 9.80665 * .5 * .009 * 24.0 * .05;
    Check(second.Valid && second.Front.EstimatedScrubWorkJoules > 0.0 &&
        second.Rear.EstimatedScrubWorkJoules == 0.0 &&
        std::abs(second.Front.EstimatedRollingWorkJoules - expectedRolling) < 1.0e-8 &&
        std::abs(second.Rear.EstimatedRollingWorkJoules - expectedRolling) < 1.0e-8,
        "observed yaw can cancel rear side scrub while true rolling persists on both axles");
    Check(second.Front.TreadCelsius > second.Rear.TreadCelsius &&
        second.Rear.TreadCelsius > first.Rear.TreadCelsius,
        "distinct rpm-free axle work heats physically supported tires differently");

    // Retain exactly one front physical point and gain a previously absent
    // rear point. The next interval may heat only the continuing point.
    const auto frontOnly = thermal.Advance(Observe(pavement, .05, 2400.0, 610.0, 5.0, 3u));
    Check(frontOnly.Rear.SupportingProbes == 0 && NoWork(frontOnly.Rear),
        "temporarily missing axle provides no contribution");
    const auto mixed = thermal.Advance(Observe(pavement, .05, 2400.0, 610.0, 5.0, 5u));
    Check(mixed.Front.SupportingProbes == 1 && mixed.Rear.SupportingProbes == 1 &&
        std::abs(mixed.Front.EstimatedRollingWorkJoules - expectedRolling * .5) < 1.0e-8 &&
        NoWork(mixed.Rear),
        "only the actual continuing probe mask authorizes first mixed-axle work");
}

void MissingPausedMalformedAndReset()
{
    SimulationSurfaceResponse pavement;
    SimulationTireThermal thermal;
    thermal.Advance(Observe(pavement));
    for (int i = 0; i < 25; ++i)
        thermal.Advance(Observe(pavement, .08, 5500.0, 3900.0, 2.0));
    const auto warm = thermal.Readout();
    Check(warm.Front.TreadCelsius > 20.0, "controlled measured work warms a live tread");
    const auto airborne = thermal.Advance(Observe(pavement, .05, 4000.0, 1900.0, 1.0, 0u));
    Check(airborne.Valid && !airborne.HasGroundGrip &&
        NoWork(airborne.Front) && NoWork(airborne.Rear) &&
        airborne.Front.TreadCelsius <= warm.Front.TreadCelsius,
        "observed airborne time can cool but creates no heating or ground authority");
    const auto firstTouch = thermal.Advance(Observe(pavement));
    Check(firstTouch.HasGroundGrip && NoWork(firstTouch.Front) && NoWork(firstTouch.Rear),
        "returning contact must establish another continuous interval");

    auto contradictory = Observe(pavement);
    contradictory.PlanarCmPerSecond = 100.0;
    Check(!thermal.Advance(contradictory).Valid && !thermal.Readout().Valid,
        "inconsistent planar observation fails closed instead of claiming progress");
    const auto secondFresh = thermal.Advance(Observe(pavement));
    Check(secondFresh.Valid && NoWork(secondFresh.Front) && secondFresh.Front.TreadCelsius > 20.0,
        "bad samples clear continuity without simulating a reset or instantly cooling a tire");
    thermal.Suspend();
    Check(!thermal.Readout().Valid, "suspended published readout gives no stale authority");
    const auto paused = thermal.Advance(Observe(pavement));
    Check(NoWork(paused.Front) && paused.Front.TreadCelsius > 20.0,
        "pause resumes heat but cannot carry an observation interval");
    const auto teleport = thermal.Advance(Observe(pavement, .05, 2400.0, 610.0, 5.0, 15u, 55u));
    Check(NoWork(teleport.Front) && NoWork(teleport.Rear) &&
        teleport.Front.TreadCelsius > 20.0, "epoch break rejects across-teleport work without clearing prior heat");
    auto stale = Observe(pavement, .05, 2400.0, 610.0, 5.0, 15u, 55u);
    stale.Surface.Corners[0].UnobservedSeconds = .04;
    Check(!thermal.Advance(stale).Valid, "stale per-corner evidence cannot certify heat");
    thermal.Reset();
    const auto cold = thermal.Advance(Observe(pavement));
    Check(cold.Valid && std::abs(cold.Front.TreadCelsius - 20.0) < 1e-9 &&
        cold.GripMultiplier == 1.0 && thermal.ConservativeRetainedGrip() == 1.0 &&
        !thermal.NeedsService(), "actual tire service/reset restores ambient fresh tires");
}

void HotRearCannotInventAuthority()
{
    SimulationSurfaceResponse pavement;
    SimulationTireThermal thermal;
    for (int i = 0; i < 500; ++i)
    {
        const auto hot = thermal.Advance(Observe(pavement, .09, 6500.0, -1700.0, 5.0));
        Check(hot.Valid && hot.GripMultiplier >= .70 && hot.GripMultiplier <= 1.0 &&
            hot.RearGripRelativeCeiling >= 0.0 && hot.RearGripRelativeCeiling <= 1.0,
            "sustained measured heating keeps whole and relative caps bounded");
    }
    const auto hot = thermal.Readout();
    Check(hot.Rear.TreadCelsius > hot.Front.TreadCelsius &&
        hot.Rear.GripMultiplier <= hot.Front.GripMultiplier &&
        thermal.ConservativeRetainedGrip() <= hot.GripMultiplier,
        "asymmetric hot rear cannot increase force over the whole-body cap");
}
} // namespace

int main()
{
    CertifiedContinuityAndYaw();
    MissingPausedMalformedAndReset();
    HotRearCannotInventAuthority();
    std::cout << "Simulation tire thermal: measured work, stale epochs, and bounded grip passed.\n";
    return EXIT_SUCCESS;
}
