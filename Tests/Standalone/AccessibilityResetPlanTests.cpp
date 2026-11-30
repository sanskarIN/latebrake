#include "Accessibility/AccessibilityPreferences.h"
#include "Accessibility/ProfileResetPlan.h"
#include "AccessibilityTestSupport.h"

using namespace latebrake::accessibility;
using namespace latebrake::accessibility::tests;

int main()
{
    ControlProfile profile = ProfileWithGamepadBindings();
    profile.name = "Custom";
    profile.haptics.masterStrength = 0.4;
    profile.readability = HighReadabilityPreset();
    profile.motion = PresetMotionComfort(MotionComfortPreset::Minimal);
    profile.assists.steering = AssistMode::Gentle;
    profile.assists.steeringStrength = 0.2;
    profile.TouchRevision();
    Require(CanActivateProfile(profile), "reset source valid");

    auto controls = BuildProfileResetPlan(profile, ProfileResetScope::Controls);
    Require(controls.available, "control reset available");
    Require(controls.requiresConfirmation, "control reset confirmation required");
    Require(controls.proposed.bindings.Size() ==
            DefaultControlProfile().bindings.Size(), "default controls proposed");
    Require(controls.proposed.readability.textScale ==
            profile.readability.textScale, "controls reset preserves readability");
    Require(controls.proposed.motion.preset == profile.motion.preset,
            "controls reset preserves motion");
    ControlProfile output;
    Require(!ApplyProfileResetPlan(controls, false, output),
            "controls reset cannot apply without confirmation");
    Require(ApplyProfileResetPlan(controls, true, output),
            "confirmed controls reset applied");
    Require(output.name == profile.name, "controls reset preserves name");

    auto presentation = BuildProfileResetPlan(
        profile, ProfileResetScope::Presentation);
    Require(presentation.available, "presentation reset available");
    Require(presentation.proposed.readability.textScale ==
            TextScalePreset::Default, "presentation resets text scale");
    Require(presentation.proposed.motion.preset ==
            MotionComfortPreset::Full, "presentation resets motion");
    Require(presentation.proposed.haptics.masterStrength == 1.0,
            "presentation resets haptics");
    Require(presentation.proposed.bindings.Size() == profile.bindings.Size(),
            "presentation preserves bindings");
    Require(presentation.proposed.assists.steering == profile.assists.steering,
            "presentation preserves assists");

    auto assistance = BuildProfileResetPlan(
        profile, ProfileResetScope::Assistance);
    Require(assistance.available, "assistance reset available");
    Require(assistance.proposed.assists.steering == AssistMode::Off,
            "assistance reset disables steering assist");
    Require(assistance.proposed.assists.steeringStrength == 0.0,
            "assistance reset clears steering strength");
    Require(assistance.proposed.readability.textScale ==
            profile.readability.textScale, "assistance reset preserves presentation");

    auto all = BuildProfileResetPlan(profile, ProfileResetScope::All);
    Require(all.available, "all reset available");
    Require(all.proposed.name == "Custom", "all reset preserves profile identity name");
    Require(all.proposed.bindings.Size() == DefaultControlProfile().bindings.Size(),
            "all reset controls");
    Require(all.proposed.readability.textScale == TextScalePreset::Default,
            "all reset readability");
    Require(all.proposed.assists.steering == AssistMode::Off,
            "all reset assistance");
    Require(all.proposed.revision > profile.revision,
            "all reset advances revision");

    auto defaults = DefaultControlProfile();
    defaults.name = "Default";
    auto noChangeControls = BuildProfileResetPlan(
        defaults, ProfileResetScope::Controls);
    Require(!noChangeControls.available,
            "already-default controls do not create reset transaction");

    ControlProfile invalid = profile;
    invalid.bindings.RemoveAction(ControlAction::Brake);
    auto invalidPlan = BuildProfileResetPlan(
        invalid, ProfileResetScope::All);
    Require(!invalidPlan.available, "invalid source requires recovery, not reset");

    return EXIT_SUCCESS;
}
