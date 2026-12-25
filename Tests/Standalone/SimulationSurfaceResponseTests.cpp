#include "Track/CircuitLayout.h"
#include "Vehicles/SimulationSurfaceResponse.h"
#include "Vehicles/SimulationAxleBrakes.h"
#include "Vehicles/ProgressiveRoadLoad.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;

void Check(bool result, const char* message)
{
    if (!result)
    {
        std::cerr << "SimulationSurfaceResponse FAIL: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

bool Unit(double value)
{
    return std::isfinite(value) && value >= 0.0 && value <= 1.0;
}

SimulationSurfaceFrame Sample(double dt, double speed, unsigned contacts = 15u,
    unsigned shoulder = 0u, std::uint64_t epoch = 22u, double past = 130.0)
{
    SimulationSurfaceFrame s{};
    s.Ground.DeltaSeconds = dt;
    s.Ground.PhysicsReady = true;
    s.PlanarSpeedCmPerSecond = speed;
    s.ContactEpoch = epoch;
    for (unsigned i = 0; i < s.Points.size(); ++i)
    {
        const bool hit = (contacts & (1u << i)) != 0u;
        const bool off = (shoulder & (1u << i)) != 0u;
        s.Ground.Probes[i] = {hit, 48.0, 0.93};
        s.Points[i] = {hit, 0.0, off ? SouthY + RoadHalfWidth + past : SouthY};
    }
    return s;
}

void MixedFootprint()
{
    SimulationSurfaceResponse model;
    const auto clean = model.Advance(Sample(.04, 2100.0));
    Check(clean.Valid && clean.HasDriveContact && clean.QualifiedProbes == 4 &&
        clean.GripMultiplier == 1.0 && clean.MotorMultiplier == 1.0 &&
        clean.RollingResistanceMultiplier == 1.0,
        "fresh four paved contacts preserve baseline mapped forces");

    const auto rear = model.Advance(Sample(.04, 2100.0, 15u, 12u, 22u, 45.0));
    Check(rear.Valid && rear.Corners[2].DistancePastPavementCm == 45.0 &&
        rear.Corners[3].ShoulderExposure == .5 && rear.ShoulderFraction == .25,
        "mixed frame uses exact nearest surveyed boundary; halfway exposure and two corners");
    Check(rear.FrontGripMultiplier == 1.0 && rear.RearGripMultiplier < rear.GripMultiplier &&
        rear.RearGripRelativeCeiling < 1.0 && rear.MotorMultiplier < 1.0 &&
        rear.RollingResistanceMultiplier > 1.0,
        "rear-only shoulder affects rear ceiling, body grip, and separate rolling resistance");

    const auto partial = SimulationSurfaceResponse{}.Advance(Sample(.04, 2000.0, 3u));
    Check(partial.Valid && partial.QualifiedProbes == 2 && partial.HasDriveContact &&
        partial.RollingResistanceMultiplier == .45 && partial.GripMultiplier == 1.0,
        "two certified clean hits admit only the existing 0.45 rolling contact scale");
}

void DistanceAndReset()
{
    SimulationSurfaceResponse one;
    SimulationSurfaceResponse partitioned;
    const auto whole = one.Advance(Sample(.10, 1200.0, 15u, 15u));
    auto last = whole;
    for (int i = 0; i < 5; ++i)
        last = partitioned.Advance(Sample(.02, 1200.0, 15u, 15u));
    Check(whole.Corners[0].Pickup > 0.0 &&
        std::abs(whole.Corners[0].Pickup - last.Corners[0].Pickup) < 1.0e-9,
        "identical travel yields the same endpoint under different clock partitions");

    SimulationSurfaceResponse movingFast;
    const auto fast = movingFast.Advance(Sample(.04, 3000.0, 15u, 15u));
    SimulationSurfaceResponse movingSlow;
    const auto slow = movingSlow.Advance(Sample(.04, 300.0, 15u, 15u));
    Check(fast.Corners[0].Pickup > slow.Corners[0].Pickup,
        "pickup tracks measured travel rather than elapsed duration alone");
    const auto standing = one.Advance(Sample(.04, 0.0));
    Check(standing.Corners[0].Pickup == whole.Corners[0].Pickup &&
        standing.Corners[0].ShoulderExposure == 0.0 && standing.GripMultiplier < 1.0,
        "stopped clean geometry is current but does not magically clean pickup");
    const auto rinsed = one.Advance(Sample(.06, 2500.0));
    Check(rinsed.Corners[0].Pickup > 0.0 &&
        rinsed.Corners[0].Pickup < standing.Corners[0].Pickup, "clean travel relaxes residue");
    const auto newEpoch = one.Advance(Sample(.04, 0.0, 15u, 0u, 23u));
    Check(newEpoch.Corners[0].Pickup == 0.0 && newEpoch.GripMultiplier == 1.0,
        "post-recovery contact authority cannot inherit stale corner state");
}

void SeparateBrakingAndRolling()
{
    // 3000/4000 cm/s components make exactly 5000 cm/s. The
    // air-drag term therefore stays 600 cm/s² even with no ground.
    const ProgressiveRoadLoadSample sample{.04, 3000.0, 4000.0, 1200.0, false, true};
    const auto aired = CalculateProgressiveRoadLoad(sample, 0.0);
    const auto rolled = CalculateProgressiveRoadLoad(sample, 1.2);
    const auto legacy = CalculateProgressiveRoadLoad(sample);
    Check(aired.Valid && rolled.Valid && std::abs(aired.DecelerationCmPerSecondSquared - 600.0) < 1e-9 &&
        std::abs(rolled.DecelerationCmPerSecondSquared - 654.0) < 1e-9 &&
        legacy.DecelerationCmPerSecondSquared > rolled.DecelerationCmPerSecondSquared,
        "contact scale applies once to rolling, never to independent quadratic air drag");
    auto arcade = sample;
    arcade.ArcadeHandling = true;
    Check(!CalculateProgressiveRoadLoad(arcade, 1.2).Valid &&
        CalculateProgressiveRoadLoad(arcade).Valid,
        "portable surface override cannot change the Arcade road-load path");

    SimulationAxleBrakeFrame brake{};
    brake.ContactSample = Sample(.05, 2000.0).Ground;
    brake.ForwardCmPerSecond = 2000.0;
    brake.MassKg = 1200.0;
    brake.HasNormalEstimate = true;
    brake.FrontNormalFraction = .5;
    brake.ServiceRequested = true;
    GripLimitedBrakingSample request{};
    request.DeltaSeconds = .05;
    request.ForwardCmPerSecond = brake.ForwardCmPerSecond;
    request.MassKg = brake.MassKg;
    request.ServiceBrakeHeld = true;
    request.ArcadeHandling = false;
    brake.ServiceCeiling = CalculateGripLimitedBraking(request);
    const auto uniform = SimulationAxleBrakes{}.Propose(brake);
    brake.RearSurfaceGrip = .72;
    const auto noRearGrip = SimulationAxleBrakes{}.Propose(brake);
    Check(uniform.Valid && noRearGrip.Valid && uniform.Front.WeightShare == .5 &&
        noRearGrip.Front.WeightShare > .5 && noRearGrip.Rear.WeightShare < .5 &&
        std::abs(noRearGrip.Front.CapacityForce + noRearGrip.Rear.CapacityForce -
            std::abs(brake.ServiceCeiling.ForwardForce)) < 1e-8,
        "per-axle observed grip redistributes but does not create or reapply the shared service cap");
}

void FreshAdmission()
{
    SimulationSurfaceResponse model;
    const auto load = model.Advance(Sample(.09, 2600.0, 15u, 15u));
    Check(load.Corners[0].Pickup > 0.0, "initial corner state is deliberately contaminated");
    const auto firstGap = model.Advance(Sample(.06, 1800.0, 1u));
    Check(firstGap.Valid && !firstGap.HasDriveContact && firstGap.QualifiedProbes == 1 &&
        !firstGap.Corners[0].Qualified && firstGap.Corners[0].Pickup > 0.0 &&
        firstGap.RollingResistanceMultiplier == 0.0,
        "one hit gives no current drive force; only short continuity metadata survives");
    for (int j = 0; j < 3; ++j)
        model.Advance(Sample(.06, 1800.0, 0u));
    const auto lost = model.Readout();
    Check(lost.Valid && lost.Corners[0].Pickup == 0.0 &&
        lost.Corners[0].UnobservedSeconds > .18 && lost.RollingResistanceMultiplier == 0.0,
        "expired contact history contributes neither carry nor invented support");
    auto pointInvalid = Sample(.05, 500.0);
    pointInvalid.Points[1].X = std::numeric_limits<double>::infinity();
    Check(!model.Advance(pointInvalid).Valid && !model.Readout().Valid,
        "nonfinite physically qualified impact point rejects the whole frame");
    auto stale = Sample(.05, 500.0, 14u, 14u);
    stale.Points[0] = {true, std::numeric_limits<double>::quiet_NaN(), 0.0};
    const auto fresh = model.Advance(stale);
    Check(fresh.Valid && fresh.QualifiedProbes == 3 && !fresh.Corners[0].Qualified &&
        Unit(fresh.GripMultiplier) && Unit(fresh.MotorMultiplier) &&
        Unit(fresh.RearGripRelativeCeiling),
        "unhit coordinate data may not influence fresh force or validity");
    model.Suspend();
    Check(!model.Readout().Valid && model.Readout().RollingResistanceMultiplier == 0.0,
        "suspension exposes no stale rolling force");
}
} // namespace

int main()
{
    MixedFootprint();
    DistanceAndReset();
    FreshAdmission();
    SeparateBrakingAndRolling();
    std::cout << "Measured surface: geometry, contact, travel partition and freshness checks passed.\n";
    return EXIT_SUCCESS;
}
