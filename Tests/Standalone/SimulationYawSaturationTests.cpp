#include "Vehicles/SimulationYawSaturation.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
using namespace latebrake;

void Check(bool ok, const char* message)
{
    if (!ok)
    {
        std::cerr << "SimulationYawSaturation FAIL: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

bool Near(double a, double b)
{
    return std::abs(a - b) < 1.e-11;
}

SimulationYawSaturationSample Slide(double elapsed = .02, double sign = 1.)
{
    SimulationYawSaturationSample s;
    s.Contact.PhysicsReady = true;
    s.Contact.DeltaSeconds = elapsed;
    s.Contact.Probes.fill({true, 58.0, 0.96});
    s.ContactEpoch = 24;
    s.LongitudinalCmPerSecond = sign * 2200.;
    s.LateralCmPerSecond = sign * 1600.;
    s.YawRadiansPerSecond = sign * .45;
    s.TargetYawRadiansPerSecond = sign * .65;
    s.ExistingYawTorque = sign * 1000000.;
    s.MassKg = 1100.;
    s.LateralAvailabilityCmPerSecondSquared = 500.;
    s.PlannedRightForce = -sign * 550000.;
    s.LateralRequestGripLimited = true;
    s.FrontAuthorityAdmitted = true;
    return s;
}

SimulationYawSaturationFrame Mature(SimulationYawSaturation& model,
    const SimulationYawSaturationSample& s)
{
    SimulationYawSaturationFrame out;
    for (int i = 0; i < 20; ++i)
        out = model.Advance(s);
    Check(out.EvidenceValid && out.Phase == SimulationYawSaturationPhase::Trimming &&
        out.YawDriveScale >= .45 && out.YawDriveScale < .55,
        "sustained lateral saturation attenuates already-existing energy-adding yaw only");
    return out;
}

void ExistingCorrectionAndPriorityPassThrough()
{
    for (double sign : {-1., 1.})
    {
        SimulationYawSaturation model;
        auto s = Slide(.02, sign);
        const auto powered = Mature(model, s);
        Check(powered.YawDriveScale * s.ExistingYawTorque * s.YawRadiansPerSecond > 0.0 &&
            std::abs(powered.YawDriveScale * s.ExistingYawTorque) < std::abs(s.ExistingYawTorque),
            "trim cannot reverse, grow, or synthesize a steering actuator command");

        s.ExistingYawTorque *= -1.0;
        auto out = model.Advance(s);
        Check(out.Phase == SimulationYawSaturationPhase::Bypassed && out.YawDriveScale == 1.0,
            "existing damping/corrective torque is unchanged even following a saturated turn");

        s = Slide(.02, sign);
        Mature(model, s);
        s.BrakePriority = true;
        out = model.Advance(s);
        Check(out.Phase == SimulationYawSaturationPhase::Bypassed && out.YawDriveScale == 1.0,
            "priority braking bypasses all new trim and clears the previous episode");

        s = Slide(.02, sign);
        Mature(model, s);
        s.TargetYawRadiansPerSecond = 0.0;
        out = model.Advance(s);
        Check(out.YawDriveScale == 1.0, "zero steering target never invokes this drive modifier");
    }
}

void SaturationMustBeObserved()
{
    SimulationYawSaturation model;
    auto sample = Slide();
    sample.PlannedRightForce *= .5;
    for (int i = 0; i < 20; ++i)
        Check(model.Advance(sample).YawDriveScale == 1.0,
            "raw demand marked grip limited is not proof the delivered lateral force occupies grip");
    sample = Slide();
    sample.LateralCmPerSecond = 250.0;
    for (int i = 0; i < 20; ++i)
        Check(model.Advance(sample).YawDriveScale == 1.0,
            "normal low-slip corner uses the original yaw path even at high lateral occupancy");
    sample = Slide();
    sample.LongitudinalCmPerSecond = 0.0;
    Check(model.Advance(sample).YawDriveScale == 1.0,
        "stationary/sideways-only motion cannot create a yaw-target limiter");
}

void CadenceAndMeasuredCatch()
{
    SimulationYawSaturation one;
    SimulationYawSaturation partitioned;
    one.Advance(Slide(.06));
    partitioned.Advance(Slide(.01));
    const auto big = one.Advance(Slide(.06));
    SimulationYawSaturationFrame last;
    double meanAuthority = 0.0;
    for (int i = 0; i < 6; ++i)
    {
        last = partitioned.Advance(Slide(.01));
        meanAuthority += last.YawDriveScale / 6.0;
    }
    Check(Near(big.EndTrimEvidence, last.EndTrimEvidence) &&
        Near(big.YawDriveScale, meanAuthority) &&
        Near(big.EndTrimEvidence, -std::expm1(-.06 / .075)),
        "same observed saturation yields the exact equal-duration endpoint and weighted mean");

    SimulationYawSaturation catchModel;
    const auto before = Mature(catchModel, Slide());
    auto recovering = Slide();
    recovering.LateralCmPerSecond = 1480.;
    const auto catchResult = catchModel.Advance(recovering);
    Check(catchResult.Phase == SimulationYawSaturationPhase::Releasing &&
        catchResult.YawDriveScale > before.YawDriveScale &&
        catchResult.YawDriveScale < 1.0,
        "declining measured slip releases trim gradually even on same-direction powered yaw");
}

void ContinuityAndFallback()
{
    SimulationYawSaturation model;
    auto sample = Slide();
    Mature(model, sample);
    sample.Contact.Probes = {};
    auto out = model.Advance(sample);
    Check(out.YawDriveScale == 1.0 && out.Phase == SimulationYawSaturationPhase::Bypassed,
        "airborne measurement cannot apply any new authority or preserve trim");
    sample = Slide();
    Check(model.Advance(sample).YawDriveScale == 1.0,
        "first reattached observation cannot author a complete measured interval");

    Mature(model, sample);
    ++sample.ContactEpoch;
    Check(model.Advance(sample).YawDriveScale == 1.0,
        "new contact epoch cannot inherit a previous yaw episode");
    Mature(model, sample);
    sample.LateralCmPerSecond *= -1.0;
    sample.PlannedRightForce *= -1.0;
    out = model.Advance(sample);
    Check(out.YawDriveScale == 1.0 && out.Phase == SimulationYawSaturationPhase::Observing,
        "new side of the slide cannot inherit previous contact-bound trim");

    sample = Slide();
    Mature(model, sample);
    sample.PlannedRightForce = std::abs(sample.PlannedRightForce);
    out = model.Advance(sample);
    Check(!out.EvidenceValid && out.YawDriveScale == 1.0,
        "lateral observation doing positive slip work cannot qualify supplemental trim");
    sample = Slide();
    sample.YawRadiansPerSecond = std::numeric_limits<double>::quiet_NaN();
    out = model.Advance(sample);
    Check(!out.EvidenceValid && out.YawDriveScale == 1.0,
        "invalid source data leaves the existing owner's inputs/authority to the existing gate");
    model.Suspend();
    Check(model.Advance(Slide()).YawDriveScale == 1.0,
        "suspension/reset reestablishes observation before trimming");
}
} // namespace

int main()
{
    ExistingCorrectionAndPriorityPassThrough();
    SaturationMustBeObserved();
    CadenceAndMeasuredCatch();
    ContinuityAndFallback();
    std::cout << "SimulationYawSaturation: all checks passed\n";
    return EXIT_SUCCESS;
}
