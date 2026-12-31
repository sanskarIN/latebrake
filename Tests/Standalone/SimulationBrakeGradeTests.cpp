#include "Vehicles/SimulationBrakeGrade.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <initializer_list>
#include <limits>

namespace
{
using namespace latebrake;

void Check(bool value, const char* detail)
{
    if (!value)
    {
        std::cerr << "SimulationBrakeGrade FAIL: " << detail << '\n';
        std::exit(EXIT_FAILURE);
    }
}

bool Close(double a, double b, double limit = 1.0e-8)
{
    return std::abs(a-b) <= limit;
}

BrakeGradeNormal Normal(double grade)
{
    const double z = 1.0/std::sqrt(1.0+grade*grade);
    return {true,-grade*z,0.0,z};
}

SimulationBrakeGradeFrame Frame(double grade = .18, double speed = 1500.0,
    double dt = .03, unsigned mask = 15u, std::uint64_t epoch = 92u)
{
    SimulationBrakeGradeFrame s{};
    s.Ground.DeltaSeconds = dt;
    s.Ground.PhysicsReady = true;
    s.Ground.ChassisVerticalSpeedCmPerSecond = grade*speed;
    s.VelocityX = speed;
    s.VelocityZ = grade*speed;
    s.ContactEpoch = epoch;
    for (unsigned i = 0; i < s.Normals.size(); ++i)
    {
        const bool observed = (mask & (1u << i)) != 0u;
        const auto n = Normal(grade);
        s.Ground.Probes[i] = {observed, 55.0, n.Z};
        if (observed)
            s.Normals[i] = n;
    }
    return s;
}

SimulationBrakeGradeOutput Confirm(SimulationBrakeGrade& state,
    const SimulationBrakeGradeFrame& good)
{
    const auto seed = state.Advance(good);
    const auto onePair = state.Advance(good);
    const auto twoPair = state.Advance(good);
    Check(seed.Valid && seed.ConfirmedSeconds == 0.0 &&
        seed.Phase == SimulationBrakeGradePhase::Pending && !seed.UseRoadTangent,
        "a single good plane establishes identity but cannot authorize a tangent");
    Check(onePair.Valid && !onePair.UseRoadTangent && Close(onePair.ConfirmedSeconds,.03),
        "one qualified coherent interval is not enough");
    Check(twoPair.Valid && twoPair.UseRoadTangent &&
        twoPair.Phase == SimulationBrakeGradePhase::RoadTangent &&
        Close(twoPair.ConfirmedSeconds,.06),
        "two consecutive correctly timed physical intervals unlock slope measurement");
    return twoPair;
}

void SignedDirectionAndRealGeometry()
{
    for (double grade : {.18, -.18})
    {
        for (double speed : {1500.0, -1500.0})
        {
            SimulationBrakeGrade gradeProbe;
            const auto measured = Confirm(gradeProbe,Frame(grade,speed,.03,7u));
            const double length = std::sqrt(1.0+grade*grade);
            Check(measured.SupportingNormals == 3 && Close(measured.Grade,grade) &&
                Close(measured.PlanarSpeedCmPerSecond,speed) &&
                Close(measured.Tangent.LongitudinalCmPerSecond,speed*length),
                "known signed ramp trajectory projects actual velocity rather than choosing a preferred direction");
            Check(Close(measured.Tangent.DirectionX,1.0/length) &&
                Close(measured.Tangent.DirectionZ,grade/length) &&
                Close(measured.GravityAlongTangentCmPerSecondSquared,-980.665*grade/length),
                "reported tangent and advisory gravity agree with an analytic unit ramp");
        }
    }
}

void FreshnessAndContradiction()
{
    SimulationBrakeGrade gradeProbe;
    const auto level = gradeProbe.Advance(Frame(0.0));
    Check(level.Valid && level.Phase == SimulationBrakeGradePhase::Flat && !level.UseRoadTangent,
        "flat floor keeps legacy brake heading");
    Confirm(gradeProbe,Frame());
    const auto newEpoch = gradeProbe.Advance(Frame(.18,1500,.03,15u,93u));
    Check(newEpoch.Valid && !newEpoch.UseRoadTangent && newEpoch.ConfirmedSeconds == 0.0,
        "a teleport generation change cannot retain old plane evidence");
    gradeProbe.Reset();
    Confirm(gradeProbe,Frame());
    const auto two = gradeProbe.Advance(Frame(.18,1500,.03,3u));
    Check(two.Valid && two.SupportingNormals == 2 &&
        two.Phase == SimulationBrakeGradePhase::InsufficientSupport && !two.UseRoadTangent,
        "same-axle support alone cannot certify a longitudinal plane");
    const auto firstBack = gradeProbe.Advance(Frame());
    Check(firstBack.Valid && !firstBack.UseRoadTangent && firstBack.ConfirmedSeconds == 0.0,
        "missing contact consumes continuity, not a delayed fallback");

    auto mixed = Frame();
    mixed.Normals[3] = Normal(-.18);
    mixed.Ground.Probes[3].GroundNormalZ = mixed.Normals[3].Z;
    const auto crest = gradeProbe.Advance(mixed);
    Check(crest.Valid && crest.Phase == SimulationBrakeGradePhase::DisagreedSurface &&
        !crest.UseRoadTangent, "both sides of a crest cannot be quietly averaged");
    auto rebound = Frame();
    rebound.VelocityZ += 600.0;
    const auto bouncing = gradeProbe.Advance(rebound);
    Check(bouncing.Valid && !bouncing.UseRoadTangent &&
        bouncing.Phase == SimulationBrakeGradePhase::DisagreedSurface,
        "vertical bounce is not tangent velocity");
    auto bad = Frame();
    bad.Ground.Probes[2].GroundNormalZ = .90;
    Check(!gradeProbe.Advance(bad).Valid && !gradeProbe.Readout().UseRoadTangent,
        "a normal cannot borrow another accepted hit's confidence");
    bad = Frame();
    bad.Normals[2].X = std::numeric_limits<double>::quiet_NaN();
    Check(!gradeProbe.Advance(bad).Valid, "malformed observation resets authority");
}

void ClockAdmission()
{
    SimulationBrakeGrade gradeProbe;
    for (int i = 0; i < 3; ++i)
    {
        const auto p = gradeProbe.Advance(Frame(.18,1500,.015));
        Check(p.Valid && !p.UseRoadTangent, "many tiny steps cannot fake elapsed confirmation");
    }
    Check(!gradeProbe.Advance(Frame(.18,1500,.015)).UseRoadTangent,
        "45ms of evidence remains below 60ms");
    Check(gradeProbe.Advance(Frame(.18,1500,.015)).UseRoadTangent,
        "the same eventual 60ms interval qualifies under smaller packets");
    gradeProbe.Suspend();
    Check(!gradeProbe.Readout().Valid && !gradeProbe.Advance(Frame()).UseRoadTangent,
        "pause cannot expose or immediately restore old tangent evidence");
}
} // namespace

int main()
{
    SignedDirectionAndRealGeometry();
    FreshnessAndContradiction();
    ClockAdmission();
    std::cout << "Simulation brake grade: signed projection, coherence, and epoch tests passed.\n";
    return EXIT_SUCCESS;
}
