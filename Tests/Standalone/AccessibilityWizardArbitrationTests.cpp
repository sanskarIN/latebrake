#include <limits>
#include "Accessibility/CalibrationWizard.h"
#include "Accessibility/InputArbitration.h"
#include "AccessibilityTestSupport.h"

using namespace latebrake::accessibility;
using namespace latebrake::accessibility::tests;

namespace
{
void Rest(CalibrationWizard& wizard)
{
    for (int i = 0; i < 10; ++i)
    {
        Require(wizard.Observe(i % 2 == 0 ? -0.002 : 0.002),
                "wizard rest sample");
    }
    Require(wizard.CanAdvance(), "wizard rest can advance");
    Require(wizard.Advance(), "wizard advances from rest");
}

void Travel(CalibrationWizard& wizard)
{
    for (int i = 0; i < 20; ++i)
    {
        const double t = static_cast<double>(i) / 19.0;
        Require(wizard.Observe(-0.95 + 1.9 * t), "wizard travel sample");
    }
    Require(wizard.CanAdvance(), "wizard travel can advance");
    Require(wizard.Advance(), "wizard advances from travel");
}
} // namespace

int main()
{
    CalibrationWizard wizard;
    Require(!wizard.Begin(InputDeviceKind::KeyboardMouse),
            "keyboard does not use analog calibration wizard");
    Require(wizard.Result().stage == CalibrationStage::Failed,
            "unsupported device fails wizard");
    Require(wizard.Begin(InputDeviceKind::Gamepad), "gamepad wizard begins");
    Require(wizard.Result().stage == CalibrationStage::SteeringRest,
            "wizard starts steering rest");

    Rest(wizard);
    Require(wizard.Result().stage == CalibrationStage::SteeringTravel,
            "steering travel stage");
    Travel(wizard);
    Require(wizard.Result().stage == CalibrationStage::ThrottleRest,
            "throttle rest stage");
    Rest(wizard);
    Require(wizard.Result().stage == CalibrationStage::ThrottleTravel,
            "throttle travel stage");
    Travel(wizard);
    Require(wizard.Result().stage == CalibrationStage::BrakeRest,
            "brake rest stage");
    Rest(wizard);
    Require(wizard.Result().stage == CalibrationStage::BrakeTravel,
            "brake travel stage");
    Travel(wizard);
    Require(wizard.Result().stage == CalibrationStage::Review,
            "review stage");
    Require(wizard.CanAdvance(), "review can complete");
    Require(wizard.Advance(), "review completed");
    const auto result = wizard.Result();
    Require(result.complete, "wizard complete");
    Require(result.stage == CalibrationStage::Complete, "complete stage");
    Require(result.calibration.Valid(), "wizard calibration valid");
    Require(result.calibration.hasSteering &&
            result.calibration.hasThrottle &&
            result.calibration.hasBrake, "all wizard axes present");

    wizard.Reset();
    Require(wizard.Result().stage == CalibrationStage::Idle, "wizard reset");
    Require(wizard.Begin(InputDeviceKind::Wheel), "wheel wizard begins");
    Require(!wizard.Observe(std::numeric_limits<double>::quiet_NaN()),
            "invalid wizard sample rejected");
    Require(wizard.Result().stage == CalibrationStage::Failed,
            "invalid sample fails wizard");

    ActionArbitrator arbitrator;
    DeviceActionCandidate candidates[2];
    candidates[0].value = {
        ControlAction::Steer,
        0.4,
        true,
        10,
        InputDeviceKind::KeyboardMouse,
        1.0,
    };
    candidates[0].activity = 0.4;
    candidates[1].value = {
        ControlAction::Steer,
        0.8,
        true,
        20,
        InputDeviceKind::Gamepad,
        1.0,
    };
    candidates[1].activity = 0.8;

    auto decision = arbitrator.Resolve(
        ControlAction::Steer, candidates, 2, 1.0);
    Require(decision.accepted, "arbitration accepts candidate");
    Require(decision.value.sourceDeviceToken == 20,
            "stronger gamepad candidate selected");
    Require(arbitrator.SelectedToken() == 20, "selected token stored");

    candidates[0].value.timestampSeconds = 1.05;
    candidates[0].activity = 0.5;
    candidates[1].value.timestampSeconds = 1.0;
    candidates[1].activity = 0.2;
    decision = arbitrator.Resolve(
        ControlAction::Steer, candidates, 2, 1.05);
    Require(decision.accepted, "current source bias still resolves");
    Require(decision.value.sourceDeviceToken == 20,
            "short hold prevents weak device swap");

    candidates[0].value.timestampSeconds = 1.3;
    candidates[0].activity = 0.95;
    decision = arbitrator.Resolve(
        ControlAction::Steer, candidates, 2, 1.3);
    Require(decision.accepted, "strong override accepted");
    Require(decision.value.sourceDeviceToken == 10,
            "strong new device can override");
    Require(decision.sourceChanged, "source change reported");

    candidates[0].value.timestampSeconds = 0.0;
    candidates[1].value.timestampSeconds = 0.0;
    decision = arbitrator.Resolve(
        ControlAction::Steer, candidates, 2, 2.0);
    Require(!decision.accepted, "stale arbitration candidates rejected");
    arbitrator.Reset();
    Require(arbitrator.SelectedToken() == 0, "arbitrator reset");

    return EXIT_SUCCESS;
}
