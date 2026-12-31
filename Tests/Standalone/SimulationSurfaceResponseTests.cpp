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
    unsigned shoulder = 0u, std::uint64_t epoch = 22u, double past = 130.0,
    double x = 0.0)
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
        s.Points[i] = {hit, x, off ? SouthY + RoadHalfWidth + past : SouthY};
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
    const auto seed = one.Advance(Sample(.10, 1200.0, 15u, 15u));
    partitioned.Advance(Sample(.02, 1200.0, 15u, 15u));
    Check(seed.Corners[0].TravelEvidence == SurfaceTravelEvidence::Baseline &&
        seed.Corners[0].Pickup == 0.0 && seed.Corners[0].ShoulderExposure == 1.0,
        "first fresh contact sets a real endpoint, not retrospective travel");

    const auto whole = one.Advance(Sample(.10, 1200.0, 15u, 15u, 22u, 130.0, 120.0));
    auto last = seed;
    double sumMean = 0.0;
    for (int i = 1; i <= 5; ++i)
    {
        last = partitioned.Advance(Sample(.02, 1200.0, 15u, 15u, 22u, 130.0, i * 24.0));
        sumMean += last.MeanPickup;
    }
    const double analyticEnd = -std::expm1(-120.0 / 260.0);
    Check(whole.Corners[0].TravelEvidence == SurfaceTravelEvidence::Measured &&
        whole.Corners[0].ObservedPlanarTravelCm == 120.0 &&
        std::abs(analyticEnd - whole.Corners[0].Pickup) < 1.0e-12 &&
        std::abs(whole.Corners[0].Pickup - last.Corners[0].Pickup) < 1.0e-12 &&
        std::abs(whole.MeanPickup - sumMean / 5.0) < 1.0e-12,
        "constant observed travel gives analytical endpoint and distance-mean under split clocks");

    SimulationSurfaceResponse movingFast;
    movingFast.Advance(Sample(.04, 3000.0, 15u, 15u));
    const auto fast = movingFast.Advance(Sample(.04, 3000.0, 15u, 15u, 22u, 130.0, 120.0));
    SimulationSurfaceResponse movingSlow;
    movingSlow.Advance(Sample(.04, 300.0, 15u, 15u));
    const auto slow = movingSlow.Advance(Sample(.04, 300.0, 15u, 15u, 22u, 130.0, 12.0));
    Check(fast.Corners[0].Pickup > slow.Corners[0].Pickup,
        "pickup tracks observed probe travel rather than elapsed duration alone");
    const auto discontinuity = one.Advance(Sample(.04, 0.0, 15u, 0u, 22u, 0.0, 120.0));
    const auto standing = one.Advance(Sample(.04, 0.0, 15u, 0u, 22u, 0.0, 120.0));
    Check(discontinuity.Corners[0].TravelEvidence == SurfaceTravelEvidence::Discontinuity &&
        standing.Corners[0].TravelEvidence == SurfaceTravelEvidence::Stationary &&
        standing.Corners[0].Pickup == whole.Corners[0].Pickup &&
        standing.Corners[0].ShoulderExposure == 0.0 && standing.GripMultiplier < 1.0,
        "jump or stopped clean geometry is current but neither can manufacture wash-off");
    const auto rinsed = one.Advance(Sample(.06, 2500.0, 15u, 0u, 22u, 0.0, 270.0));
    Check(rinsed.Corners[0].Pickup > 0.0 &&
        rinsed.Corners[0].Pickup < standing.Corners[0].Pickup, "real clean travel relaxes residue");
    const auto newEpoch = one.Advance(Sample(.04, 0.0, 15u, 0u, 23u));
    Check(newEpoch.Corners[0].Pickup == 0.0 && newEpoch.GripMultiplier == 1.0,
        "post-recovery contact authority cannot inherit stale corner state");
}

void MeasuredCornersAndRecontact()
{
    SimulationSurfaceResponse model;
    auto seed = Sample(.10, 0.0, 15u, 15u);
    seed.YawRadiansPerSecond = 2.0;
    model.Advance(seed);
    auto turning = seed;
    turning.Points[0].X = 20.0;
    turning.Points[1].X = 35.0;
    turning.Points[3].X = 5.0;
    const auto mixed = model.Advance(turning);
    Check(mixed.Corners[0].ObservedPlanarTravelCm == 20.0 &&
        mixed.Corners[1].ObservedPlanarTravelCm == 35.0 &&
        mixed.Corners[2].ObservedPlanarTravelCm == 0.0 &&
        mixed.Corners[1].Pickup > mixed.Corners[0].Pickup &&
        mixed.Corners[0].Pickup > mixed.Corners[2].Pickup,
        "real yaw provides an envelope, not a common fictitious corner travel");
    auto unhit = turning;
    unhit.Ground.Probes[1] = {};
    model.Advance(unhit);
    auto returned = turning;
    returned.Points[1].X = 53.0;
    const auto shortGap = model.Advance(returned);
    Check(shortGap.Corners[1].TravelEvidence == SurfaceTravelEvidence::Baseline &&
        shortGap.Corners[1].ObservedPlanarTravelCm == 0.0 &&
        shortGap.Corners[1].Pickup == mixed.Corners[1].Pickup,
        "short missing-probe history may retain pickup but cannot bridge an unseen path");
    returned.Points[1].X = 500.0;
    const auto jumped = model.Advance(returned);
    Check(jumped.Corners[1].TravelEvidence == SurfaceTravelEvidence::Discontinuity &&
        jumped.Corners[1].Pickup == shortGap.Corners[1].Pickup &&
        jumped.Corners[0].TravelEvidence == SurfaceTravelEvidence::Stationary,
        "one implausible chord is rebased without mutating valid stationary corners");
    returned.Points[1].X = 520.0;
    const auto resumed = model.Advance(returned);
    Check(resumed.Corners[1].TravelEvidence == SurfaceTravelEvidence::Measured &&
        resumed.Corners[1].Pickup > jumped.Corners[1].Pickup,
        "a real pair after rebasing can advance the observed corner");
    returned.ContactEpoch++;
    const auto newVisit = model.Advance(returned);
    Check(newVisit.Corners[1].TravelEvidence == SurfaceTravelEvidence::Baseline &&
        newVisit.Corners[1].Pickup == 0.0 && newVisit.Corners[1].ShoulderExposure == 1.0,
        "teleport clears both carried residue and the previous measured position");
}

void EdgeExposurePartition()
{
    SimulationSurfaceResponse one;
    SimulationSurfaceResponse split;
    for (auto* m : std::array<SimulationSurfaceResponse*, 2>{&one, &split})
    {
        m->Advance(Sample(.10, 1500.0, 15u, 15u));
        const auto soiled = m->Advance(Sample(.10, 1500.0, 15u, 15u, 22u, 130.0, 150.0));
        Check(soiled.Corners[0].Pickup > .4, "warm starting pickup produces a rate switch");
        const auto resetPoint = m->Advance(Sample(.01, 900.0, 15u, 15u, 22u, 0.0, 150.0));
        Check(resetPoint.Corners[0].TravelEvidence == SurfaceTravelEvidence::Discontinuity &&
            resetPoint.Corners[0].Pickup == soiled.Corners[0].Pickup,
            "no missing path is simulated before the actual edge interval");
    }
    const auto whole = one.Advance(Sample(.10, 900.0, 15u, 15u, 22u, 90.0, 150.0));
    const auto a = split.Advance(Sample(.05, 900.0, 15u, 15u, 22u, 45.0, 150.0));
    const auto b = split.Advance(Sample(.05, 900.0, 15u, 15u, 22u, 90.0, 150.0));
    Check(a.Corners[0].ShoulderExposure == .5 &&
        whole.Corners[0].ObservedPlanarTravelCm == 90.0 &&
        whole.Corners[0].TravelEvidence == SurfaceTravelEvidence::Measured &&
        std::abs(whole.Corners[0].Pickup - b.Corners[0].Pickup) < 1.0e-12 &&
        std::abs(whole.MeanPickup - (a.MeanPickup + b.MeanPickup) * .5) < 1.0e-12,
        "edge exposure ramp splits exactly across a cleanup-to-pickup rate crossing");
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
    model.Advance(Sample(.09, 2600.0, 15u, 15u));
    const auto load = model.Advance(Sample(.09, 2600.0, 15u, 15u, 22u, 130.0, 220.0));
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
    auto yawInvalid = Sample(.04, 2000.0);
    yawInvalid.YawRadiansPerSecond = std::numeric_limits<double>::quiet_NaN();
    const auto yawUnavailable = model.Advance(yawInvalid);
    Check(yawUnavailable.Valid && yawUnavailable.HasDriveContact &&
        yawUnavailable.Corners[0].TravelEvidence == SurfaceTravelEvidence::Discontinuity &&
        yawUnavailable.Corners[0].ObservedPlanarTravelCm == 0.0 &&
        yawUnavailable.Corners[0].ShoulderExposure == 0.0,
        "missing optional angular evidence cannot grant travel or revoke real direct contact");
    const auto freshYaw = model.Advance(Sample(.04, 2000.0));
    Check(freshYaw.Corners[0].TravelEvidence == SurfaceTravelEvidence::Baseline,
        "a valid yaw after bad evidence starts a new witness instead of bridging the gap");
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
    MeasuredCornersAndRecontact();
    EdgeExposurePartition();
    SeparateBrakingAndRolling();
    std::cout << "Measured surface: geometry, contact, travel partition and freshness checks passed.\n";
    return EXIT_SUCCESS;
}
