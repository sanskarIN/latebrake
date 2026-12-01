#include "InputControlTestFixtures.h"
#include "Input/BindingConflictDetector.h"
#include "Input/ControlProfileValidation.h"

#include <cstdlib>
#include <iostream>

namespace
{
using namespace latebrake;
using namespace input_test;

void Require(bool value, const char* message)
{
    if (!value)
    {
        std::cerr << "InputControlProfileCore: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void CatalogAndDefaults()
{
    static_assert(InputActionCount == 20);
    Require(InputActionName(InputAction::Steer) == "Steer", "steer name");
    Require(TraitsFor(InputAction::Brake).SafetyCriticalRelease,
            "brake release safety");
    Require(TraitsFor(InputAction::MenuNext).Repeatable,
            "menu navigation repeats");
    Require(!ActionAllowedInContext(
                InputAction::MenuNext, InputContext::Driving),
            "menu next not driving");
    Require(ActionAllowedInContext(
                InputAction::Pause, InputContext::Driving),
            "pause driving");
    Require(ActionAllowedInContext(
                InputAction::Pause, InputContext::Menu),
            "pause menu");

    const auto layout = Layout();
    Require(layout.Valid(), "fixture layout valid");
    const auto profile = Profile();
    Require(ControlProfileIdentityValid(profile), "profile identity");
    const auto report = ValidateControlProfile(profile);
    Require(report.Valid(), "default profile validates");
    Require(profile.Bindings.Size() == 17, "all default bindings");
    Require(profile.Bindings.CountAction(InputAction::Steer) == 3,
            "two keyboard plus one analog steer");
    Require(profile.Bindings.CountAction(InputAction::Throttle) == 2,
            "keyboard and gamepad throttle");
    Require(profile.Bindings.CountAction(InputAction::Pause) == 2,
            "pause on both devices");
    Require(profile.PreferredDevice == InputDeviceKind::Gamepad,
            "default preferred gamepad");
}

void BindingRules()
{
    BindingSet set;
    ControlBinding left;
    left.Action = InputAction::Steer;
    left.Control = ButtonControl(InputDeviceKind::KeyboardMouse, 20);
    left.Behavior = BindingBehavior::Hold;
    left.Polarity = BindingPolarity::Negative;
    Require(left.Valid(), "digital negative axis valid");
    Require(set.Insert(left), "insert left");
    Require(!set.Insert(left), "exact duplicate denied");

    auto right = left;
    right.Control.Code = 21;
    right.Polarity = BindingPolarity::Positive;
    Require(set.Insert(right), "insert right");

    ControlBinding analog;
    analog.Action = InputAction::Steer;
    analog.Control = AxisControl(InputDeviceKind::Gamepad, 50);
    analog.Behavior = BindingBehavior::Analog;
    Require(analog.Valid(), "analog steer valid");
    Require(set.Insert(analog), "insert analog");

    ControlBinding invalid = analog;
    invalid.Behavior = BindingBehavior::Momentary;
    Require(!invalid.Valid(), "analog axis cannot be momentary");

    ControlBinding unsafe;
    unsafe.Action = InputAction::Brake;
    unsafe.Control = ButtonControl(InputDeviceKind::KeyboardMouse, 30);
    unsafe.Behavior = BindingBehavior::Toggle;
    unsafe.Polarity = BindingPolarity::Positive;
    Require(!unsafe.Valid(), "brake cannot toggle");

    Require(left.DigitalAxisValue(true) == -1.0, "left signed");
    Require(right.DigitalAxisValue(true) == 1.0, "right signed");
    Require(right.DigitalAxisValue(false) == 0.0, "released digital neutral");
}

void ConflictMatrix()
{
    BindingSet set;
    ControlBinding a;
    a.Action = InputAction::Pause;
    a.Control = ButtonControl(InputDeviceKind::KeyboardMouse, 40);
    a.Behavior = BindingBehavior::Momentary;
    Require(set.Insert(a), "pause insert");

    auto b = a;
    b.Action = InputAction::MenuConfirm;
    Require(set.Insert(b), "same physical different action accepted for audit");
    auto conflicts = DetectBindingConflicts(set);
    Require(conflicts.HasConflicts() && conflicts.Count == 1,
            "physical collision reported");
    Require(conflicts.At(0)->Kind == BindingConflictKind::PhysicalCollision,
            "collision kind");

    BindingSet chords;
    auto plain = a;
    plain.Control.Code = 41;
    auto shifted = plain;
    shifted.Action = InputAction::MenuBack;
    shifted.Control.ModifierMask = 1;
    Require(chords.Insert(plain), "plain chord");
    Require(chords.Insert(shifted), "modified chord");
    conflicts = DetectBindingConflicts(chords);
    Require(conflicts.Count == 1 &&
            conflicts.At(0)->Kind == BindingConflictKind::ModifierShadow,
            "modifier shadow");

    BindingSet axes;
    ControlBinding steer;
    steer.Action = InputAction::Steer;
    steer.Control = AxisControl(InputDeviceKind::Gamepad, 70);
    steer.Behavior = BindingBehavior::Analog;
    Require(axes.Insert(steer), "steer axis");
    auto throttle = steer;
    throttle.Action = InputAction::Throttle;
    Require(axes.Insert(throttle), "same analog admitted for conflict audit");
    conflicts = DetectBindingConflicts(axes);
    Require(conflicts.Count == 1 &&
            conflicts.At(0)->Kind == BindingConflictKind::AnalogCollision,
            "analog collision");
}

void CoverageAndMutations()
{
    auto profile = Profile();
    auto coverage = MeasureActionCoverage(profile.Bindings);
    Require(coverage.MissingDrivingActions == 0, "driving coverage");
    Require(coverage.MissingMenuActions == 0, "menu coverage");

    auto incomplete = MakeEmptyControlProfile(88, "Incomplete");
    const auto report = ValidateControlProfile(incomplete);
    Require(!report.Valid(), "missing required actions denied");
    Require(report.MissingDrivingActions == 3, "three driving axes required");
    Require(report.MissingMenuActions == 5, "five menu actions required");

    ControlProfileValidationPolicy editing;
    editing.RequireDrivingCoverage = false;
    editing.RequireMenuCoverage = false;
    Require(ValidateControlProfile(incomplete, editing).Valid(),
            "incomplete editor draft can be inspected");

    profile.PreferredDevice = InputDeviceKind::Unknown;
    Require(!ValidateControlProfile(profile).Valid(),
            "unknown preferred device denied");
}
} // namespace

int main()
{
    CatalogAndDefaults();
    BindingRules();
    ConflictMatrix();
    CoverageAndMutations();
    std::cout << "Control profile core tests passed.\n";
    return EXIT_SUCCESS;
}
