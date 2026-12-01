#pragma once

#include "Controls/ControlProfilePersistence.h"
#include <array>
#include <cstddef>
#include <string_view>

namespace latebrake::controls
{
enum class ControlPresetId : std::uint8_t
{
    KeyboardArcade,
    GamepadBalanced,
    GamepadPrecision,
    WheelBaseline,
    TouchBalanced,
    AccessibilityOneHanded,
    AccessibilityLowDexterity,
    Count
};

struct ControlPresetDescriptor final
{
    ControlPresetId Id = ControlPresetId::GamepadBalanced;
    std::string_view Name{};
    DeviceKind PrimaryDevice = DeviceKind::Unknown;
    AccessibilityPreset Accessibility = AccessibilityPreset::Default;
    bool RequiresCalibration = false;
    bool SupportsDriving = true;
    bool SupportsMenus = true;
};

inline constexpr std::array<ControlPresetDescriptor,
    static_cast<std::size_t>(ControlPresetId::Count)> ControlPresetCatalog{{
    {ControlPresetId::KeyboardArcade,"Keyboard Arcade",DeviceKind::KeyboardMouse,AccessibilityPreset::Default,false,true,true},
    {ControlPresetId::GamepadBalanced,"Gamepad Balanced",DeviceKind::Gamepad,AccessibilityPreset::Default,true,true,true},
    {ControlPresetId::GamepadPrecision,"Gamepad Precision",DeviceKind::Gamepad,AccessibilityPreset::ReducedRumble,true,true,true},
    {ControlPresetId::WheelBaseline,"Wheel Baseline",DeviceKind::SteeringWheel,AccessibilityPreset::Default,true,true,true},
    {ControlPresetId::TouchBalanced,"Touch Balanced",DeviceKind::Touch,AccessibilityPreset::HighReadability,false,true,true},
    {ControlPresetId::AccessibilityOneHanded,"One-Handed",DeviceKind::Gamepad,AccessibilityPreset::OneHanded,true,true,true},
    {ControlPresetId::AccessibilityLowDexterity,"Low Dexterity",DeviceKind::Gamepad,AccessibilityPreset::LowDexterity,true,true,true},
}};

inline const ControlPresetDescriptor* FindPreset(ControlPresetId id) noexcept
{
    const auto index=static_cast<std::size_t>(id);
    return index<ControlPresetCatalog.size()?&ControlPresetCatalog[index]:nullptr;
}

inline PersistedControlProfile BuildPreset(ControlPresetId id)
{
    PersistedControlProfile result;
    const auto* descriptor=FindPreset(id);if(!descriptor)return result;
    result.Identity.Name=std::string(descriptor->Name);
    result.Accessibility=PresetOptions(descriptor->Accessibility);
    if(descriptor->PrimaryDevice==DeviceKind::KeyboardMouse)
    {
        result.Bindings=DefaultKeyboardProfile();
        result.Keyboard.SteeringRampSeconds=0.12;
        result.Keyboard.PedalRampSeconds=0.05;
    }
    else
    {
        result.Bindings=DefaultGamepadProfile();
        result.GamepadAxes=DefaultGamepadAxes();
        if(id==ControlPresetId::GamepadPrecision)
        {
            result.GamepadAxes.SteeringCurve=SteeringCurve(1.1,0.95);
            result.Rumble.MasterScale=0.45;
        }
        if(id==ControlPresetId::AccessibilityOneHanded)
        {
            result.GamepadAxes.SteeringCurve=SteeringCurve(0.35,0.90);
            result.Rumble.MasterScale=0.55;
        }
        if(id==ControlPresetId::AccessibilityLowDexterity)
        {
            result.GamepadAxes.Steering.InnerDeadzone=0.12;
            result.GamepadAxes.SteeringCurve=SteeringCurve(0.20,0.85);
            result.Rumble.MasterScale=0.35;
        }
    }
    ProfileIdentity identity=result.Identity;
    (void)result.Bindings.SetIdentity(identity);
    return result;
}

struct PresetMatch final
{
    ControlPresetId Id=ControlPresetId::GamepadBalanced;
    double Distance=std::numeric_limits<double>::infinity();
    bool Exact=false;
    bool Valid=false;
};

inline PresetMatch ClosestPreset(const PersistedControlProfile& profile) noexcept
{
    PresetMatch best;if(!profile.Valid())return best;
    for(const auto& descriptor:ControlPresetCatalog)
    {
        auto candidate=BuildPreset(descriptor.Id);if(!candidate.Valid())continue;
        double distance=0.0;
        distance+=std::abs(profile.Accessibility.HudScale-candidate.Accessibility.HudScale);
        distance+=std::abs(profile.Accessibility.UiScale-candidate.Accessibility.UiScale);
        distance+=std::abs(profile.Accessibility.RumbleScale-candidate.Accessibility.RumbleScale);
        distance+=std::abs(profile.GamepadAxes.SteeringCurve.Expo-candidate.GamepadAxes.SteeringCurve.Expo);
        distance+=std::abs(static_cast<double>(profile.Bindings.Size())-static_cast<double>(candidate.Bindings.Size()))*0.1;
        if(distance<best.Distance){best.Id=descriptor.Id;best.Distance=distance;best.Exact=distance<=1.0e-9;best.Valid=true;}
    }
    return best;
}

} // namespace latebrake::controls
