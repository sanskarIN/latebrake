#include "InputControlTestFixtures.h"
#include "Input/ControlProfileDiff.h"
#include "Input/ControlProfileHistory.h"
#include "Input/InputBindingEditor.h"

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
        std::cerr << "InputProfileEditing: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

ControlBinding GhostBinding(std::uint16_t code)
{
    ControlBinding binding;
    binding.Action = InputAction::GhostToggle;
    binding.Control =
        ButtonControl(InputDeviceKind::KeyboardMouse, code);
    binding.Behavior = BindingBehavior::Toggle;
    binding.Polarity = BindingPolarity::Full;
    return binding;
}

void TransactionalEditor()
{
    auto profile = Profile();
    const auto original = profile;
    InputBindingEditor editor;
    Require(editor.Begin(profile), "begin edit");
    Require(editor.SetName("Custom controls"), "rename");
    Require(editor.AddBinding(GhostBinding(30)), "add ghost toggle");

    auto accessibility =
        MakeAccessibilityPreset(AccessibilityPreset::Readability);
    accessibility.MenuHoldSeconds = 0.35;
    Require(editor.SetAccessibility(accessibility),
            "accessibility edit");
    Require(editor.HasChanges(), "dirty state");
    Require(editor.CurrentConflicts().Count == 0,
            "new control conflict free");
    Require(editor.Validate().Valid(), "edited profile valid");
    Require(editor.Commit(profile), "commit transaction");
    Require(profile.Revision == original.Revision + 1,
            "revision incremented");
    Require(profile.Name() == "Custom controls", "name committed");
    Require(profile.Bindings.Size() == original.Bindings.Size() + 1,
            "binding committed");

    const auto diff = DiffControlProfiles(original, profile);
    Require(diff.SameIdentity && diff.Changed(), "profile diff");
    bool sawName = false;
    bool sawAccessibility = false;
    bool sawBinding = false;
    for (std::size_t i = 0; i < diff.Count; ++i)
    {
        sawName |= diff.Changes[i].Kind ==
            ControlProfileChangeKind::Name;
        sawAccessibility |= diff.Changes[i].Kind ==
            ControlProfileChangeKind::Accessibility;
        sawBinding |= diff.Changes[i].Kind ==
            ControlProfileChangeKind::BindingAdded;
    }
    Require(sawName && sawAccessibility && sawBinding,
            "diff categories");
}

void ConflictCannotCommit()
{
    auto profile = Profile();
    InputBindingEditor editor;
    Require(editor.Begin(profile), "begin conflict edit");
    ControlBinding conflict;
    conflict.Action = InputAction::GhostToggle;
    conflict.Control = Layout().KeyboardPause;
    conflict.Behavior = BindingBehavior::Toggle;
    Require(editor.AddBinding(conflict), "conflicting binding staged");
    Require(editor.CurrentConflicts().HasConflicts(),
            "conflict visible");
    Require(!editor.Validate().Valid(), "conflict invalidates profile");
    Require(!editor.Commit(profile), "conflict commit denied");
    editor.Cancel();
    Require(!editor.HasChanges(), "cancel clears dirty");
}

void HistoryRoundTrip()
{
    auto first = Profile();
    ControlProfileHistory history;
    Require(history.Bind(first), "history bind");

    auto second = first;
    second.SetName("Second");
    second.BumpRevision();
    Require(history.Commit(second), "history commit second");

    auto third = second;
    third.Accessibility =
        MakeAccessibilityPreset(
            AccessibilityPreset::MinimalMotionAndVibration);
    third.BumpRevision();
    Require(history.Commit(third), "history commit third");
    Require(history.UndoCount() == 2, "two undo states");
    Require(history.Undo(), "undo third");
    Require(history.Read()->Name() == "Second", "second restored");
    Require(history.Undo(), "undo second");
    Require(history.Read()->Name() == first.Name(), "first restored");
    Require(!history.Undo(), "no earlier history");
    Require(history.Redo(), "redo second");
    Require(history.Redo(), "redo third");
    Require(history.Read()->Accessibility.Motion ==
            MotionPreference::Minimal,
            "third accessibility restored");
    Require(!history.Redo(), "redo exhausted");
}

void CloneAndPresets()
{
    const auto source = Profile();
    const auto clone = CloneAsNewProfile(source, 999, "Clone");
    Require(ControlProfileIdentityValid(clone), "clone identity");
    Require(clone.ProfileId == 999 && clone.Revision == 1,
            "clone new revision domain");
    Require(!SameControlProfileIdentity(source, clone),
            "clone independent identity");

    const auto readable =
        MakeAccessibilityPreset(AccessibilityPreset::Readability);
    Require(readable.Valid() && readable.HighContrast &&
            readable.TextScale > 1.0,
            "readability preset");
    const auto minimal =
        ResolveAccessibilityRuntime(
            MakeAccessibilityPreset(
                AccessibilityPreset::MinimalMotionAndVibration));
    Require(!minimal.AnimateCameraEffects &&
            minimal.VibrationScale == 0.0,
            "minimal motion runtime");
}
} // namespace

int main()
{
    TransactionalEditor();
    ConflictCannotCommit();
    HistoryRoundTrip();
    CloneAndPresets();
    std::cout << "Input profile editing tests passed.\n";
    return EXIT_SUCCESS;
}
