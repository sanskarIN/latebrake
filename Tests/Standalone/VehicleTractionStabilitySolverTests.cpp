#include "Vehicles/VehicleTractionStabilitySolver.h"

#include <cmath>
#include <iostream>
#include <limits>
#include <string>

namespace
{
void Require(bool condition, const std::string& message)
{
    if (!condition)
    {
        std::cerr << "FAIL: " << message << "\n";
        std::exit(1);
    }
}

latebrake::AutomaticTransmissionState ForwardGear(int gear = 2, bool shifting = false)
{
    return {true, gear, 4200, 0.96, shifting, true, shifting ? 0.05 : 0.0};
}

latebrake::AutomaticTransmissionState ReverseGear()
{
    return {true, -1, 2100, 0.94, false, true, 0.0};
}

latebrake::VehicleTractionFrame BaseFrame(double dt = 1.0 / 60.0)
{
    latebrake::VehicleTractionFrame f{};
    f.DeltaSeconds = dt;
    f.MassKg = 1400.0;
    f.ForwardCmPerSecond = 2600.0;
    f.LateralCmPerSecond = 320.0;
    f.ThrottleInput = 0.0;
    f.SteeringInput = 0.25;
    f.ServiceBrakeHeld = false;
    f.HandbrakeHeld = false;
    f.ArcadeHandling = false;
    f.RequestedMotorForceMagnitude = 1.2e6;
    f.SlipDampingRatePerSecond = 6.5;
    f.TireGripMultiplier = 1.0;
    f.DamageGripMultiplier = 1.0;
    f.ServiceBrakeHeatMultiplier = 1.0;
    f.ContactTractionScale = 1.0;
    f.RearSupportFraction = 1.0;
    f.Surface = latebrake::VehicleSurfaceKind::DryAsphalt;
    f.Transmission = ForwardGear();
    f.ContinuityEpoch = 1;
    return f;
}

void TestTimestepConsistency()
{
    auto simulate = [](int stepsPerSecond) {
        latebrake::VehicleTractionStabilitySolver solver;
        const double dt = 1.0 / static_cast<double>(stepsPerSecond);
        double vx = 2800.0;
        double vy = 350.0;
        latebrake::VehicleTractionOutput last{};
        const int totalSteps = static_cast<int>(std::round(0.6 * stepsPerSecond));
        for (int i = 0; i < totalSteps; ++i)
        {
            auto f = BaseFrame(dt);
            f.ForwardCmPerSecond = vx;
            f.LateralCmPerSecond = vy;
            f.ServiceBrakeHeld = true;
            f.Surface = (i < totalSteps / 3)
                ? latebrake::VehicleSurfaceKind::DryAsphalt
                : latebrake::VehicleSurfaceKind::WetAsphalt;
            last = solver.Advance(f);
            Require(last.Valid, "simulation frame must remain valid");
            vx += (last.LongitudinalForce / f.MassKg) * dt;
            vy += (last.LateralForce / f.MassKg) * dt;
        }
        struct Summary { double vx; double vy; double grip; double frontNormal; };
        return Summary{vx, vy, last.EffectiveSurfaceGrip, last.FrontNormalFraction};
    };

    const auto r120 = simulate(120);
    const auto r60 = simulate(60);
    const auto r30 = simulate(30);

    Require(std::abs(r120.grip - r60.grip) < 0.005,
            "surface grip blend should be timestep-invariant (120Hz vs 60Hz)");
    Require(std::abs(r60.grip - r30.grip) < 0.01,
            "surface grip blend should be timestep-invariant (60Hz vs 30Hz)");
    Require(std::abs(r120.frontNormal - r60.frontNormal) < 0.005,
            "weight transfer should be timestep-invariant (120Hz vs 60Hz)");
    Require(std::abs(r120.vx - r60.vx) < 25.0,
            "braking velocity trajectory should stay consistent across 120Hz/60Hz");
    Require(std::abs(r120.vy - r60.vy) < 15.0,
            "lateral slip decay should stay consistent across 120Hz/60Hz");
}

void TestFrictionCircleAndWeightTransfer()
{
    latebrake::VehicleTractionStabilitySolver solver;
    for (int i = 0; i < 30; ++i)
    {
        auto f = BaseFrame(1.0 / 60.0);
        f.ServiceBrakeHeld = true;
        f.LateralCmPerSecond = 650.0;
        f.Surface = latebrake::VehicleSurfaceKind::WetAsphalt;
        const auto out = solver.Advance(f);
        Require(out.Valid, "trail-braking frame must be valid");
        Require(out.LongitudinalForce < 0.0,
                "braking forward motion must produce negative longitudinal force");
        Require(out.LateralForce < 0.0,
                "positive lateral slip must produce opposing negative lateral force");
        Require(out.CombinedAccelerationCmPerSecondSquared <=
                out.CombinedBudgetCmPerSecondSquared + 1.0e-5,
                "combined braking + lateral acceleration must obey friction circle");
        Require(out.FrontNormalFraction >= latebrake::VehicleTractionStabilitySolver::MinimumAxleNormalFraction &&
                out.FrontNormalFraction <= latebrake::VehicleTractionStabilitySolver::MaximumAxleNormalFraction,
                "front normal fraction must stay within physical bounds");
        Require(std::abs((out.FrontNormalFraction + out.RearNormalFraction) - 1.0) < 1.0e-12,
                "front + rear normal fractions must sum to 1.0");
    }
    Require(solver.LastOutput().FrontNormalFraction >
            latebrake::VehicleTractionStabilitySolver::StaticFrontNormalFraction + 0.03,
            "sustained braking must shift normal load forward");

    solver.Reset();
    for (int i = 0; i < 30; ++i)
    {
        auto f = BaseFrame(1.0 / 60.0);
        f.ForwardCmPerSecond = 1200.0;
        f.LateralCmPerSecond = 520.0;
        f.ThrottleInput = 1.0;
        f.SteeringInput = 0.85;
        f.RequestedMotorForceMagnitude = 3.5e6;
        f.Surface = latebrake::VehicleSurfaceKind::Gravel;
        const auto out = solver.Advance(f);
        Require(out.Valid, "corner-exit frame must be valid");
        Require(out.Interlock == latebrake::TransmissionInterlockState::ForwardDrive,
                "forward drive interlock expected");
        Require(out.CombinedAccelerationCmPerSecondSquared <=
                out.CombinedBudgetCmPerSecondSquared + 1.0e-5,
                "combined propulsion + lateral acceleration must obey friction circle");
        Require(out.FrictionCircleLimited,
                "excessive motor force on gravel during cornering must be grip-limited");
    }
    Require(solver.LastOutput().RearNormalFraction >
            (1.0 - latebrake::VehicleTractionStabilitySolver::StaticFrontNormalFraction) + 0.01,
            "sustained acceleration must shift normal load rearward");
}

void TestReverseAndNeutralTransmissionSafety()
{
    latebrake::VehicleTractionStabilitySolver solver;

    auto f = BaseFrame();
    f.ForwardCmPerSecond = 1800.0;
    f.ThrottleInput = -1.0;
    f.Transmission = ForwardGear(3);
    auto out = solver.Advance(f);
    Require(out.Valid, "opposing direction frame valid");
    Require(out.Interlock == latebrake::TransmissionInterlockState::OpposingDirectionBraking,
            "reverse pedal while moving forward must engage opposing-direction braking");
    Require(out.LongitudinalForce < 0.0 && out.BrakingDecelerationCmPerSecondSquared > 0.0,
            "opposing direction must apply bounded braking force");

    f = BaseFrame();
    f.ThrottleInput = 1.0;
    f.Transmission = {false, 0, 900, 0.0, false, false, 0.0};
    out = solver.Advance(f);
    Require(out.Valid, "neutral frame valid");
    Require(out.Interlock == latebrake::TransmissionInterlockState::NeutralCoast,
            "invalid or gear-0 transmission must enforce neutral coast");
    Require(out.LongitudinalForce == 0.0,
            "neutral coast must produce zero longitudinal drive force");

    f = BaseFrame();
    f.ThrottleInput = 1.0;
    f.Transmission = ForwardGear(2, true);
    out = solver.Advance(f);
    Require(out.Valid && out.Interlock == latebrake::TransmissionInterlockState::ShiftCut,
            "shifting transmission must enforce ShiftCut");
    Require(out.LongitudinalForce == 0.0,
            "ShiftCut must not emit uncoupled drive force");

    f = BaseFrame();
    f.ForwardCmPerSecond = -20.0;
    f.LateralCmPerSecond = 0.0;
    f.ThrottleInput = -0.8;
    f.Transmission = ReverseGear();
    out = solver.Advance(f);
    Require(out.Valid && out.Interlock == latebrake::TransmissionInterlockState::ReverseDrive,
            "reverse gear near stop must allow ReverseDrive");
    Require(out.LongitudinalForce < 0.0,
            "ReverseDrive must apply negative longitudinal force");
}

void TestInvalidInputAndRecovery()
{
    latebrake::VehicleTractionStabilitySolver solver;
    auto good = BaseFrame();
    good.ServiceBrakeHeld = true;
    Require(solver.Advance(good).Valid, "initial valid frame");

    auto nanFrame = good;
    nanFrame.ForwardCmPerSecond = std::numeric_limits<double>::quiet_NaN();
    auto badOut = solver.Advance(nanFrame);
    Require(!badOut.Valid && badOut.LongitudinalForce == 0.0 && badOut.LateralForce == 0.0,
            "NaN speed must fail closed with zero forces");
    Require(!solver.HasContinuity(), "NaN frame must clear continuity");

    auto hitch = good;
    hitch.DeltaSeconds = 0.50;
    Require(!solver.Advance(hitch).Valid, "oversized dt (>0.10s) must be rejected");

    auto recovered = solver.Advance(good);
    Require(recovered.Valid, "valid frame after suspension must recover cleanly");
    Require(std::isfinite(recovered.LongitudinalForce) &&
            std::isfinite(recovered.LateralForce),
            "recovered outputs must be finite");

    auto newEpoch = good;
    newEpoch.ContinuityEpoch = 2;
    auto epochOut = solver.Advance(newEpoch);
    Require(epochOut.Valid && epochOut.RecoveredFromDiscontinuity,
            "epoch bump must reset continuity and flag discontinuity recovery");
}
} // namespace

int main()
{
    TestTimestepConsistency();
    TestFrictionCircleAndWeightTransfer();
    TestReverseAndNeutralTransmissionSafety();
    TestInvalidInputAndRecovery();
    return 0;
}
