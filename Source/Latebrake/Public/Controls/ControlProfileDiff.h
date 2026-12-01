#pragma once

#include "Controls/ControlConflictResolver.h"
#include "Controls/ControlProfilePersistence.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
struct BindingChange final
{
    ControlAction Action = ControlAction::None;
    PhysicalControl Before{};
    PhysicalControl After{};
    bool Added = false;
    bool Removed = false;
    bool Changed = false;
    bool Valid = false;
};

struct ProfileDiff final
{
    std::array<BindingChange, MaximumBindings * 2> Bindings{};
    std::size_t BindingChanges = 0;
    std::size_t AddedBindings = 0;
    std::size_t RemovedBindings = 0;
    std::size_t ChangedBindings = 0;
    AccessibilityDelta Accessibility{};
    bool CalibrationChanged = false;
    bool KeyboardChanged = false;
    bool RumbleChanged = false;
    bool NameChanged = false;
    bool HasBreakingChange = false;
    bool Valid = false;
};

inline const ActionBinding* PrimaryBinding(const ControlBindingProfile& profile,
                                           ControlAction action) noexcept
{
    const auto found = profile.Find(action, true);
    return found ? profile.At(*found) : nullptr;
}

inline bool SameCalibration(const AxisCalibration& a, const AxisCalibration& b) noexcept
{
    return Approx(a.Raw.Minimum,b.Raw.Minimum)&&Approx(a.Raw.Center,b.Raw.Center)&&
           Approx(a.Raw.Maximum,b.Raw.Maximum)&&Approx(a.InnerDeadzone,b.InnerDeadzone)&&
           Approx(a.OuterDeadzone,b.OuterDeadzone)&&a.Inverted==b.Inverted&&
           a.Centered==b.Centered&&a.Validated==b.Validated;
}

inline ProfileDiff DiffProfiles(const PersistedControlProfile& before,
                                const PersistedControlProfile& after) noexcept
{
    ProfileDiff diff;
    if(!before.Valid()||!after.Valid())return diff;
    for(std::uint8_t raw=1;raw<static_cast<std::uint8_t>(ControlAction::Count);++raw)
    {
        const auto action=static_cast<ControlAction>(raw);
        const auto* a=PrimaryBinding(before.Bindings,action);
        const auto* b=PrimaryBinding(after.Bindings,action);
        if(!a&&!b)continue;
        BindingChange change;change.Action=action;
        if(!a&&b){change.After=b->Control;change.Added=true;change.Valid=true;++diff.AddedBindings;}
        else if(a&&!b){change.Before=a->Control;change.Removed=true;change.Valid=true;++diff.RemovedBindings;}
        else if(a&&b&&a->Control!=b->Control){change.Before=a->Control;change.After=b->Control;change.Changed=true;change.Valid=true;++diff.ChangedBindings;}
        if(change.Valid&&diff.BindingChanges<diff.Bindings.size())diff.Bindings[diff.BindingChanges++]=change;
        if(change.Removed&&RequiredAction(action))diff.HasBreakingChange=true;
    }
    diff.Accessibility=CompareAccessibility(before.Accessibility,after.Accessibility);
    diff.CalibrationChanged=!SameCalibration(before.GamepadAxes.Steering,after.GamepadAxes.Steering)||
        !SameCalibration(before.GamepadAxes.Throttle,after.GamepadAxes.Throttle)||
        !SameCalibration(before.GamepadAxes.Brake,after.GamepadAxes.Brake)||
        before.GamepadAxes.SteeringCurve.Kind!=after.GamepadAxes.SteeringCurve.Kind||
        !Approx(before.GamepadAxes.SteeringCurve.Expo,after.GamepadAxes.SteeringCurve.Expo);
    diff.KeyboardChanged=!Approx(before.Keyboard.SteeringRampSeconds,after.Keyboard.SteeringRampSeconds)||
        !Approx(before.Keyboard.SteeringReleaseSeconds,after.Keyboard.SteeringReleaseSeconds)||
        before.Keyboard.BrakeOverridesThrottle!=after.Keyboard.BrakeOverridesThrottle;
    diff.RumbleChanged=!Approx(before.Rumble.MasterScale,after.Rumble.MasterScale)||
        !Approx(before.Rumble.ImpactScale,after.Rumble.ImpactScale)||
        before.Rumble.ReduceRapidPulses!=after.Rumble.ReduceRapidPulses;
    diff.NameChanged=before.Identity.Name!=after.Identity.Name;
    diff.Valid=diff.Accessibility.Valid;return diff;
}

} // namespace latebrake::controls
