#include "Accessibility/BindingMap.h"
#include "Accessibility/ControlProfile.h"
#include "Accessibility/ProfileHistory.h"
#include "Accessibility/ProfileMigration.h"
#include "Accessibility/ProfileValidation.h"
#include "AccessibilityTestSupport.h"

#include <limits>

using namespace latebrake::accessibility;
using namespace latebrake::accessibility::tests;

int main()
{
    BindingMap map = DefaultKeyboardBindings();
    Require(map.Size() >= 10, "default keyboard populated");
    Require(map.HasRequiredDrivingBindings(), "driving defaults complete");
    Require(map.HasRequiredMenuBindings(), "menu defaults complete");
    Require(!map.FirstConflict().HasConflict(), "default bindings conflict free");

    ControlBinding duplicate{
        ControlAction::Throttle,
        BindingContext::Driving,
        Key(87),
        false,
        1.0,
    };
    Require(!map.Add(duplicate), "exact duplicate rejected");
    auto conflict = map.ValidateCandidate({
        ControlAction::Brake,
        BindingContext::Driving,
        Key(87),
        false,
        1.0,
    });
    Require(conflict.kind == BindingConflictKind::SameSignalSameContext,
            "same key conflict identified");
    Require(!map.Add({
        ControlAction::Nitro,
        BindingContext::Driving,
        Key(1),
        false,
        1.0,
    }), "reserved key rejected");

    const auto throttle = map.Find(
        ControlAction::Throttle,
        InputDeviceKind::KeyboardMouse,
        BindingContext::Driving);
    Require(throttle.has_value(), "throttle binding found");
    Require(map.Replace(*throttle, {
        ControlAction::Throttle,
        BindingContext::Driving,
        Key(85),
        false,
        1.0,
    }), "replace with free key");
    Require(!map.Replace(*throttle, {
        ControlAction::Throttle,
        BindingContext::Driving,
        Key(83),
        false,
        1.0,
    }), "replace into brake conflict rejected");

    const auto beforeRemove = map.Size();
    Require(map.Remove(*throttle), "binding removed");
    Require(map.Size() + 1 == beforeRemove, "remove compacts map");
    Require(map.CountAction(ControlAction::Throttle) == 0, "throttle removed");
    Require(map.Add({
        ControlAction::Throttle,
        BindingContext::Driving,
        Key(85),
        false,
        1.0,
    }), "throttle restored");

    ControlProfile profile = DefaultControlProfile();
    Require(CanActivateProfile(profile), "default profile valid");
    Require(profile.SetName("Accessible GT"), "name changed");
    Require(profile.name == "Accessible GT", "name stored");
    const auto revisionAfterName = profile.revision;
    Require(!profile.SetName(""), "empty name denied");
    Require(profile.revision == revisionAfterName, "failed name change inert");

    DeviceCalibration pad;
    pad.device = InputDeviceKind::Gamepad;
    pad.hasSteering = true;
    pad.hasThrottle = true;
    pad.hasBrake = true;
    pad.steering.innerDeadzone = 0.08;
    Require(profile.SetCalibration(pad), "gamepad calibration replaced");
    const auto* readPad = profile.Calibration(InputDeviceKind::Gamepad);
    Require(readPad && readPad->steering.innerDeadzone == 0.08,
            "calibration read back");
    Require(!profile.SetCalibration({}), "unknown calibration rejected");

    auto report = ValidateControlProfile(profile);
    Require(report.Ok(), "modified profile valid");

    ControlProfile missing = profile;
    missing.bindings.RemoveAction(ControlAction::Throttle);
    report = ValidateControlProfile(missing);
    Require(report.Contains(ProfileValidationCode::MissingThrottle),
            "missing throttle diagnosed");
    Require(!CanActivateProfile(missing), "incomplete profile inactive");

    ControlProfile badHaptic = profile;
    badHaptic.haptics.masterStrength = 2.0;
    Require(ValidateControlProfile(badHaptic).Contains(
        ProfileValidationCode::InvalidHaptics), "haptic range diagnosed");

    ControlProfile badAssist = profile;
    badAssist.assists.steering = AssistMode::Off;
    badAssist.assists.steeringStrength = 0.2;
    Require(ValidateControlProfile(badAssist).Contains(
        ProfileValidationCode::InvalidAssist), "off assist cannot keep strength");

    ProfileHistory history;
    Require(history.Reset(profile), "history initialized");
    ControlProfile second = profile;
    Require(second.SetName("Second"), "second profile named");
    Require(history.Commit(second), "second profile committed");
    ControlProfile third = second;
    Require(third.SetName("Third"), "third profile named");
    Require(history.Commit(third), "third profile committed");
    Require(history.UndoDepth() == 2, "undo depth tracks commits");
    Require(history.Undo(), "undo third");
    Require(history.Current()->name == "Second", "undo restored second");
    Require(history.Redo(), "redo third");
    Require(history.Current()->name == "Third", "redo restored third");
    Require(history.Undo(), "undo before new branch");
    ControlProfile fork = *history.Current();
    Require(fork.SetName("Fork"), "fork named");
    Require(history.Commit(fork), "fork commit");
    Require(!history.CanRedo(), "new commit clears redo");

    ControlProfile old = DefaultControlProfile();
    old.version = 1;
    old.revision = 2;
    old.bindings.RemoveAction(ControlAction::MenuAccept);
    old.bindings.RemoveAction(ControlAction::MenuBack);
    Require(MigrateControlProfile(old) == MigrationResult::Migrated,
            "v1 migrated");
    Require(old.version == CurrentControlProfileVersion, "migration current");
    Require(old.bindings.CountAction(ControlAction::MenuAccept) == 1,
            "migration adds accept");
    Require(old.bindings.CountAction(ControlAction::MenuBack) == 1,
            "migration adds back");
    Require(CanActivateProfile(old), "migrated profile valid");
    Require(MigrateControlProfile(old) == MigrationResult::NoChange,
            "current profile unchanged");

    ControlProfile future = profile;
    future.version = CurrentControlProfileVersion + 1;
    Require(MigrateControlProfile(future) ==
            MigrationResult::UnsupportedFutureVersion, "future rejected");

    return EXIT_SUCCESS;
}
