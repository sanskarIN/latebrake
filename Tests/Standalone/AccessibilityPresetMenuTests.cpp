#include "Accessibility/DeviceCapabilities.h"
#include "Accessibility/MenuModel.h"
#include "Accessibility/PresetCatalog.h"
#include "AccessibilityTestSupport.h"

using namespace latebrake::accessibility;
using namespace latebrake::accessibility::tests;

int main()
{
    for (const auto id : {
            ControlPresetId::KeyboardDefault,
            ControlPresetId::GamepadDefault,
            ControlPresetId::GamepadLowMotion,
            ControlPresetId::WheelDefault,
            ControlPresetId::HighReadability})
    {
        const auto description = DescribePreset(id);
        Require(!description.name.empty(), "preset has name");
        Require(!description.summary.empty(), "preset has summary");
        const auto profile = MakePreset(id);
        Require(CanActivateProfile(profile), "preset profile valid");
        Require(profile.name == description.name, "preset profile name");
    }

    auto keyboard = MakePreset(ControlPresetId::KeyboardDefault);
    Require(keyboard.preferredDevice == InputDeviceKind::KeyboardMouse,
            "keyboard preset device");
    auto gamepad = MakePreset(ControlPresetId::GamepadDefault);
    Require(gamepad.preferredDevice == InputDeviceKind::Gamepad,
            "gamepad preset device");
    Require(gamepad.bindings.HasRequiredDrivingBindings(),
            "gamepad driving complete");
    auto lowMotion = MakePreset(ControlPresetId::GamepadLowMotion);
    Require(lowMotion.motion.preset == MotionComfortPreset::Reduced,
            "low-motion preset reduced motion");
    Require(lowMotion.readability.reduceFlashing,
            "low-motion preset reduces flashing");
    auto wheel = MakePreset(ControlPresetId::WheelDefault);
    Require(wheel.preferredDevice == InputDeviceKind::Wheel,
            "wheel preset device");
    Require(wheel.bindings.CountAction(ControlAction::ShiftUp) == 1,
            "wheel preset paddle up");
    auto readable = MakePreset(ControlPresetId::HighReadability);
    Require(readable.readability.textScale == TextScalePreset::Large,
            "readability preset larger text");
    Require(readable.readability.colorIndependentSignals,
            "readability preset redundant signaling");

    const auto padCapabilities = DefaultCapabilities(InputDeviceKind::Gamepad);
    Require(padCapabilities.Valid(), "gamepad capabilities valid");
    Require(HasCapability(
        padCapabilities.capabilities,
        DeviceCapability::AnalogSteering), "gamepad analog steering");
    Require(HasCapability(
        padCapabilities.capabilities,
        DeviceCapability::Haptics), "gamepad haptics");
    Require(!HasCapability(
        padCapabilities.capabilities,
        DeviceCapability::ForceFeedback), "gamepad no assumed force feedback");

    for (std::size_t i = 0; i < gamepad.bindings.Size(); ++i)
    {
        const auto* binding = gamepad.bindings.At(i);
        Require(binding != nullptr, "preset binding exists");
        Require(DeviceSupportsBinding(padCapabilities, *binding),
                "default gamepad binding supported");
    }
    Require(UnsupportedBindingCount(padCapabilities, gamepad.bindings) == 0,
            "gamepad preset no unsupported bindings");

    const auto wheelCapabilities = DefaultCapabilities(InputDeviceKind::Wheel);
    Require(HasCapability(
        wheelCapabilities.capabilities,
        DeviceCapability::ForceFeedback), "wheel can advertise force feedback");
    Require(UnsupportedBindingCount(wheelCapabilities, wheel.bindings) == 0,
            "wheel preset supported by wheel capability model");

    auto menu = BuildAccessibilityMenu(readable);
    Require(menu.count > 30, "accessibility menu comprehensive");
    Require(menu.Selected() != nullptr, "menu has selectable row");
    Require(menu.Selected()->kind != AccessibilityMenuRowKind::Header,
            "selection skips header");
    const auto original = menu.selected;
    Require(menu.Move(1), "menu moves forward");
    Require(menu.selected != original, "forward changes selection");
    Require(menu.Selected()->kind != AccessibilityMenuRowKind::Header,
            "forward navigation skips headers");
    Require(menu.Move(-1), "menu moves backward");
    Require(menu.selected == original, "backward returns selection");
    Require(!menu.Select(menu.count), "out-of-range selection rejected");

    bool sawThrottle = false;
    bool sawReadability = false;
    bool sawDiagnostics = false;
    for (std::size_t i = 0; i < menu.count; ++i)
    {
        const auto& row = menu.rows[i];
        sawThrottle = sawThrottle || row.action == ControlAction::Throttle;
        sawReadability = sawReadability ||
            row.section == AccessibilityMenuSection::Readability;
        sawDiagnostics = sawDiagnostics ||
            row.section == AccessibilityMenuSection::Diagnostics;
    }
    Require(sawThrottle, "menu exposes throttle binding");
    Require(sawReadability, "menu exposes readability");
    Require(sawDiagnostics, "menu exposes diagnostics");

    auto invalid = readable;
    invalid.bindings.RemoveAction(ControlAction::Brake);
    menu = BuildAccessibilityMenu(invalid);
    bool brakeWarning = false;
    for (std::size_t i = 0; i < menu.count; ++i)
    {
        brakeWarning = brakeWarning ||
            (menu.rows[i].action == ControlAction::Brake &&
             menu.rows[i].warning);
    }
    Require(brakeWarning, "missing brake visibly warned");

    return EXIT_SUCCESS;
}
