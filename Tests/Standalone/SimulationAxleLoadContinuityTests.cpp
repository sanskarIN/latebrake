#include "Vehicles/SimulationAxleLoadContinuity.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;

void Check(bool success, const char* message)
{
    if (!success)
    {
        std::cerr << "SimulationAxleLoadContinuity FAIL: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

bool Near(double a, double b, double eps = 1e-10)
{
    return std::abs(a - b) <= eps;
}

SimulationAxleLoadSample Frame(double dt, double vx, unsigned mask = 15u,
    std::uint64_t epoch = 17)
{
    SimulationAxleLoadSample sample{};
    sample.Ground.DeltaSeconds = dt;
    sample.Ground.PhysicsReady = true;
    sample.PlacementEpoch = epoch;
    sample.VelocityX = vx;
    for (unsigned i = 0; i < sample.Ground.Probes.size(); ++i)
        sample.Ground.Probes[i] = {(mask & (1u << i)) != 0u, 48.0, 0.94};
    return sample;
}

constexpr double LoadedVelocity = 1008.0;

SimulationAxleLoadFrame BrakeIntoFront(SimulationAxleLoadContinuity& model)
{
    SimulationAxleLoadFrame out;
    for (int i = 0; i <= 14; ++i)
        out = model.Advance(Frame(.02, 1400.0 - i * 28.0));
    Check(out.Valid && out.Phase == SimulationAxleLoadPhase::Tracking &&
        out.Transfer.HasEstimate && out.Transfer.AccelerationCmPerSecondSquared < 0.0 &&
        out.Transfer.FrontWeightFraction > 0.65 && out.ConservativeRearFraction < .67 &&
        Near(out.Transfer.FrontWeightFraction + out.Transfer.RearWeightFraction, 1.0),
        "full coherent braking estimates bounded load using the real existing solver");
    return out;
}

void ContactLossDoesNotAddRearTorque()
{
    SimulationAxleLoadContinuity model;
    const auto front = BrakeIntoFront(model);
    const auto three = model.Advance(Frame(.02, LoadedVelocity, 7));
    Check(three.Valid && three.Phase == SimulationAxleLoadPhase::PartialContact &&
        !three.Transfer.HasEstimate && three.Transfer.FrontWeightFraction == 0.5 &&
        three.Transfer.RearWeightFraction == 0.5 &&
        Near(three.ConservativeRearFraction, front.ConservativeRearFraction) &&
        Near(three.Transfer.RearDriveScale, .75 * front.Transfer.RearDriveScale) &&
        three.Transfer.RearDriveScale < front.Transfer.RearDriveScale,
        "one missing probe never restores rear authority or reports old axle fractions");

    const auto frontOnly = model.Advance(Frame(.02, LoadedVelocity, 3));
    Check(frontOnly.Phase == SimulationAxleLoadPhase::UnsupportedRear &&
        !frontOnly.Transfer.HasEstimate && frontOnly.Transfer.RearDriveScale == 0.0,
        "two front hits do not provide rear traction");
    const auto airborne = model.Advance(Frame(.02, LoadedVelocity, 0));
    Check(airborne.Phase == SimulationAxleLoadPhase::UnsupportedRear &&
        airborne.Transfer.RearDriveScale == 0.0 && !airborne.Transfer.HasEstimate,
        "airborne state cannot use remembered tire authority");

    auto reacq = model.Advance(Frame(.02, LoadedVelocity));
    Check(reacq.Valid && !reacq.Transfer.HasEstimate &&
        reacq.Phase == SimulationAxleLoadPhase::Reacquiring &&
        reacq.FullSupportSeconds == 0.0,
        "recontact's first full endpoint establishes a baseline only");
    for (int i = 0; i < 3; ++i)
    {
        reacq = model.Advance(Frame(.02, LoadedVelocity));
        Check(!reacq.Transfer.HasEstimate, "qualification interval cannot publish retrospectively");
    }
    const auto resumed = model.Advance(Frame(.02, LoadedVelocity));
    Check(resumed.Phase == SimulationAxleLoadPhase::Tracking &&
        resumed.Transfer.HasEstimate && Near(resumed.Transfer.FrontWeightFraction, .5) &&
        resumed.Transfer.RearDriveScale > reacq.Transfer.RearDriveScale &&
        resumed.Transfer.RearDriveScale <= reacq.Transfer.RearDriveScale + .05 + 1e-10,
        "reacquired rest estimate is fresh; rear torque restoration has no sharp jump");
}

void PartitionedRearRelease()
{
    SimulationAxleLoadContinuity coarse;
    SimulationAxleLoadContinuity fine;
    const auto start = BrakeIntoFront(coarse);
    BrakeIntoFront(fine);
    auto c = coarse.Advance(Frame(.09, LoadedVelocity, 7));
    auto f = c;
    c = coarse.Advance(Frame(.09, LoadedVelocity, 7));
    Check(Near(c.ConservativeRearFraction, start.ConservativeRearFraction),
        "rear restriction remains at the exact hold endpoint");
    c = coarse.Advance(Frame(.08, LoadedVelocity, 7));
    for (int i = 0; i < 13; ++i)
        f = fine.Advance(Frame(.02, LoadedVelocity, 7));
    Check(!c.Transfer.HasEstimate && !f.Transfer.HasEstimate &&
        Near(c.ConservativeRearFraction, start.ConservativeRearFraction + .2) &&
        Near(c.Transfer.RearDriveScale, f.Transfer.RearDriveScale) &&
        c.Transfer.RearDriveScale <= .75,
        "post-hold recovery integrates only admitted interval and cannot exceed current contact");
}

void ContactAndMotionDiscontinuities()
{
    SimulationAxleLoadContinuity model;
    BrakeIntoFront(model);
    auto differentFloor = Frame(.02, LoadedVelocity);
    differentFloor.Ground.Probes[2].DistanceCm += 25.0;
    const auto floor = model.Advance(differentFloor);
    Check(floor.Valid && floor.Phase == SimulationAxleLoadPhase::Reacquiring &&
        floor.FullSupportSeconds == 0.0 && !floor.Transfer.HasEstimate,
        "probe depth discontinuity rebases even with the same contact count");

    SimulationAxleLoadContinuity sideJump;
    BrakeIntoFront(sideJump);
    auto sideways = Frame(.02, LoadedVelocity);
    sideways.VelocityY = 650.0;
    const auto jumped = sideJump.Advance(sideways);
    Check(jumped.Valid && !jumped.Transfer.HasEstimate &&
        jumped.Phase == SimulationAxleLoadPhase::Reacquiring,
        "large orthogonal delta-v cannot certify an unchanged longitudinal load");

    SimulationAxleLoadContinuity bounce;
    BrakeIntoFront(bounce);
    auto strongVertical = Frame(.02, LoadedVelocity);
    strongVertical.Ground.ChassisVerticalSpeedCmPerSecond = 160.0;
    const auto vertical = bounce.Advance(strongVertical);
    Check(vertical.Valid && vertical.Phase == SimulationAxleLoadPhase::PartialContact &&
        !vertical.Transfer.HasEstimate && vertical.ConservativeRearFraction < 1.0,
        "vertical bounce cannot advance a quieter load estimate despite four recent rays");
}

void FreshRestAndReset()
{
    SimulationAxleLoadContinuity rest;
    SimulationAxleLoadFrame output;
    for (int i = 0; i < 7; ++i)
        output = rest.Advance(Frame(.02, 0.0));
    Check(output.Valid && output.Transfer.HasEstimate &&
        output.Transfer.FrontWeightFraction == 0.5 && output.Transfer.RearDriveScale == 1.0,
        "fresh full stationary observation has nominal axle load, not a penalty");

    SimulationAxleLoadContinuity moved;
    BrakeIntoFront(moved);
    const auto newEpoch = moved.Advance(Frame(.02, 0.0, 15, 18));
    Check(newEpoch.Valid && !newEpoch.Transfer.HasEstimate &&
        newEpoch.FullSupportSeconds == 0.0 && newEpoch.Transfer.RearDriveScale == 1.0,
        "new placement does not carry old load/cap, even before current support is confirmed");

    SimulationAxleLoadContinuity invalid;
    BrakeIntoFront(invalid);
    auto malformed = Frame(.02, LoadedVelocity);
    malformed.Ground.Probes[2].DistanceCm = std::numeric_limits<double>::quiet_NaN();
    const auto rejected = invalid.Advance(malformed);
    Check(!rejected.Valid && rejected.Transfer.RearDriveScale == 0.0 &&
        !rejected.Transfer.HasEstimate, "corrupt frame is not an observed gap");
    auto restart = invalid.Advance(Frame(.02, 0.0, 7));
    Check(restart.Valid && !restart.Transfer.HasEstimate && restart.Transfer.RearDriveScale == .75,
        "re-entry after corrupted evidence cannot reuse or invent an archived axle load");
    BrakeIntoFront(invalid);
    invalid.Suspend();
    restart = invalid.Advance(Frame(.02, 0.0));
    Check(restart.Valid && !restart.Transfer.HasEstimate && restart.FullSupportSeconds == 0.0,
        "pause or driver reset requires a new measured pair");
}
} // namespace

int main()
{
    ContactLossDoesNotAddRearTorque();
    PartitionedRearRelease();
    ContactAndMotionDiscontinuities();
    FreshRestAndReset();
    std::cout << "SimulationAxleLoadContinuity: all checks passed\n";
    return EXIT_SUCCESS;
}
