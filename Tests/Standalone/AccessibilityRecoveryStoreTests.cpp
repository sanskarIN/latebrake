#include "Accessibility/AccessibilityPreferences.h"
#include <string>
#include "Accessibility/ControlProfileStore.h"
#include "Accessibility/ProfileRecovery.h"
#include "Accessibility/ProfileImportReview.h"
#include "AccessibilityTestSupport.h"

using namespace latebrake::accessibility;
using namespace latebrake::accessibility::tests;

int main()
{
    ControlProfile base = DefaultControlProfile();
    ControlProfileStore store;
    Require(store.Reset(base), "profile store initialized");
    Require(store.Size() == 1, "store starts one profile");
    Require(store.Active() && store.Active()->name == "Default",
            "default active profile");

    for (int i = 1; i < static_cast<int>(ControlProfileStore::Capacity); ++i)
    {
        auto profile = base;
        Require(profile.SetName("Profile " + std::to_string(i)), "profile renamed");
        Require(store.Add(profile), "profile added");
    }
    Require(store.Size() == ControlProfileStore::Capacity, "store reaches capacity");
    auto overflow = base;
    overflow.SetName("Overflow");
    Require(!store.Add(overflow), "store overflow rejected");
    auto duplicate = base;
    duplicate.SetName("Profile 1");
    Require(!store.Add(duplicate), "duplicate name rejected");
    Require(store.Select(4), "profile selection");
    Require(store.ActiveIndex() == 4, "active index updated");
    Require(store.Remove(2), "profile removed");
    Require(store.ActiveIndex() == 3, "active index shifts after earlier removal");
    Require(store.Size() == ControlProfileStore::Capacity - 1, "remove decrements size");
    Require(!store.Select(99), "invalid selection rejected");

    auto replacement = *store.At(1);
    Require(replacement.SetName("Replacement"), "replacement renamed");
    Require(store.Replace(1, replacement), "profile replaced");
    Require(store.At(1)->name == "Replacement", "replacement stored");
    auto nameConflict = replacement;
    nameConflict.SetName(store.At(0)->name);
    Require(!store.Replace(1, nameConflict), "replacement duplicate name rejected");

    ControlProfile invalid = base;
    invalid.bindings.RemoveAction(ControlAction::Steer);
    Require(DiagnoseRecoveryReason(invalid) ==
            RecoveryReason::MissingRequiredBindings, "missing steer recovery reason");
    const auto plan = BuildRecoveryPlan(invalid);
    Require(plan.available, "recovery plan available");
    Require(plan.requiresUserConfirmation, "recovery requires confirmation");
    Require(!plan.changes.Equal(), "recovery changes visible");
    ControlProfile recovered;
    Require(!ApplyRecoveryPlan(plan, false, recovered),
            "recovery never applies without confirmation");
    Require(ApplyRecoveryPlan(plan, true, recovered),
            "confirmed recovery applies");
    Require(CanActivateProfile(recovered), "recovered profile valid");

    ControlProfile future = base;
    future.version = CurrentControlProfileVersion + 1;
    const auto futurePlan = BuildRecoveryPlan(future);
    Require(futurePlan.reason == RecoveryReason::UnsupportedVersion,
            "future version recovery reason");
    Require(!futurePlan.available, "future profile not silently downgraded");

    ControlProfile imported = ProfileWithGamepadBindings();
    imported.assists.steering = AssistMode::Gentle;
    imported.assists.steeringStrength = 0.2;
    imported.motion = PresetMotionComfort(MotionComfortPreset::Reduced);
    const auto snapshot = EncodeProfileSnapshot(imported);
    auto review = ReviewProfileImport(snapshot, base);
    Require(review.canImport, "valid import accepted for review");
    Require(review.requiresConfirmation, "changed import needs confirmation");
    bool sawBindings = false;
    bool sawAssist = false;
    bool sawMotion = false;
    for (std::size_t i = 0; i < review.count; ++i)
    {
        sawBindings = sawBindings ||
            review.codes[i] == ImportReviewCode::ReplacesBindings;
        sawAssist = sawAssist ||
            review.codes[i] == ImportReviewCode::EnablesAssistance;
        sawMotion = sawMotion ||
            review.codes[i] == ImportReviewCode::ChangesMotionComfort;
    }
    Require(sawBindings, "import reports binding replacement");
    Require(sawAssist, "import reports newly enabled assist");
    Require(sawMotion, "import reports motion change");

    auto corrupted = snapshot;
    corrupted.name[0] ^= 1;
    review = ReviewProfileImport(corrupted, base);
    Require(!review.canImport, "corrupt import denied");
    Require(review.codes[0] == ImportReviewCode::InvalidEnvelope,
            "corrupt envelope reason");

    return EXIT_SUCCESS;
}
