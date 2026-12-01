#include "Accessibility/AccessibilityPreferences.h"
#include "Accessibility/AssistedInputPolicy.h"
#include "AccessibilityTestSupport.h"

#include <cmath>
#include <limits>

using namespace latebrake::accessibility;
using namespace latebrake::accessibility::tests;

int main()
{
    HapticPreferences haptics;
    auto h = ResolveHaptics(haptics, 0.5, 0.25, 1.0);
    Require(h.active, "haptics active");
    Require(std::abs(h.engine - 0.35) < 1e-12, "engine haptic scaled");
    Require(std::abs(h.road - 0.15) < 1e-12, "road haptic scaled");
    Require(h.impact == 1.0, "impact haptic scaled");
    haptics.enabled = false;
    Require(!ResolveHaptics(haptics, 1.0, 1.0, 1.0).active,
            "disabled haptics silent");
    haptics.enabled = true;
    haptics.masterStrength = 5.0;
    Require(!ResolveHaptics(haptics, 1.0, 1.0, 1.0).active,
            "invalid haptics fail silent");

    auto full = ResolveMotionComfort(PresetMotionComfort(MotionComfortPreset::Full));
    auto reduced = ResolveMotionComfort(PresetMotionComfort(MotionComfortPreset::Reduced));
    auto minimal = ResolveMotionComfort(PresetMotionComfort(MotionComfortPreset::Minimal));
    Require(full.valid && reduced.valid && minimal.valid, "motion presets valid");
    Require(full.cameraShakeScale == 1.0, "full motion preserved");
    Require(reduced.cameraShakeScale <= 0.45, "reduced shake capped");
    Require(reduced.speedFovScale <= 0.55, "reduced fov capped");
    Require(minimal.cameraShakeScale == 0.0, "minimal shake disabled");
    Require(minimal.speedFovScale == 0.0, "minimal speed fov disabled");
    Require(minimal.horizonLock, "minimal horizon locked");

    auto readable = HighReadabilityPreset();
    auto readout = ResolveReadability(readable);
    Require(readout.valid, "readability preset valid");
    Require(readout.textScale > 1.0, "readability text enlarged");
    Require(readout.highContrastMarkers, "high contrast markers");
    Require(readout.reduceFlashing, "flash reduction");
    Require(readout.colorIndependentSignals, "color-independent signals");
    const auto flash = ResolveFlashPolicy(readable);
    Require(!flash.allowRapidPulse, "reduced-flash policy no rapid pulse");
    Require(!FlashTransitionAllowed(flash, 1.0, 1.5), "early flash blocked");
    Require(FlashTransitionAllowed(flash, 1.0, 2.0), "slow flash allowed");

    ReadabilityPreferences standard;
    const auto standardFlash = ResolveFlashPolicy(standard);
    Require(standardFlash.allowRapidPulse, "default allows bounded pulse");
    Require(FlashTransitionAllowed(standardFlash, 1.0, 1.3),
            "default pulse interval accepted");

    DriverCommand input{0.8, 1.0, 0.1, true};
    AssistanceObservation observation;
    observation.recommendedSteering = 0.2;
    observation.recommendedThrottleCeiling = 0.6;
    observation.recommendedBrakeFloor = 0.5;
    observation.steeringQualified = true;
    observation.throttleQualified = true;
    observation.brakeQualified = true;
    observation.raceActive = true;
    observation.playerControl = true;

    AssistPreferences assists;
    assists.steering = AssistMode::Gentle;
    assists.throttle = AssistMode::Moderate;
    assists.braking = AssistMode::Moderate;
    assists.steeringStrength = 0.25;
    assists.throttleSmoothing = 0.5;
    assists.brakeSupport = 0.5;
    Require(assists.Valid(), "assist preferences valid");

    auto result = ApplyAssistance(input, observation, assists);
    Require(result.qualified, "assistance qualified");
    Require(result.steeringApplied, "steering assistance applied");
    Require(result.throttleApplied, "throttle assistance applied");
    Require(result.brakingApplied, "brake assistance applied");
    Require(result.command.steering < input.steering, "steering moves toward recommendation");
    Require(result.command.throttle < input.throttle, "assist never adds throttle");
    Require(result.command.brake > input.brake, "assist may add brake support");
    Require(result.command.handbrake == input.handbrake, "handbrake preserved");

    observation.raceActive = false;
    result = ApplyAssistance(input, observation, assists);
    Require(!result.qualified, "inactive race blocks assist");
    observation.raceActive = true;
    observation.playerControl = false;
    result = ApplyAssistance(input, observation, assists);
    Require(!result.qualified, "non-player control blocks assist");
    observation.playerControl = true;

    DriverCommand invalid = input;
    invalid.steering = std::numeric_limits<double>::quiet_NaN();
    Require(!ApplyAssistance(invalid, observation, assists).qualified,
            "invalid driver command blocks assist");

    AssistPreferences off;
    Require(off.Valid(), "all-off assists valid");
    result = ApplyAssistance(input, observation, off);
    Require(result.qualified, "off policy still produces valid raw command");
    Require(!result.steeringApplied && !result.throttleApplied && !result.brakingApplied,
            "off policy applies no assistance");
    Require(result.command.steering == input.steering, "off steering unchanged");
    Require(result.command.throttle == input.throttle, "off throttle unchanged");
    Require(result.command.brake == input.brake, "off brake unchanged");

    Require(AssistBlend(1.0, AssistMode::Gentle) == 0.25,
            "gentle capped at quarter");
    Require(AssistBlend(1.0, AssistMode::Moderate) == 0.5,
            "moderate capped at half");
    Require(AssistBlend(1.0, AssistMode::Off) == 0.0,
            "off blend zero");

    return EXIT_SUCCESS;
}
