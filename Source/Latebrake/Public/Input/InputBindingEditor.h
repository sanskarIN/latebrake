#pragma once

#include "Input/ControlProfileValidation.h"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace latebrake
{
class InputBindingEditor final
{
public:
    void Reset() noexcept
    {
        Original = {};
        Working = {};
        Editing = false;
        Dirty = false;
    }

    bool Begin(const ControlProfile& source) noexcept
    {
        if (!ControlProfileIdentityValid(source))
        {
            return false;
        }
        Original = source;
        Working = source;
        Editing = true;
        Dirty = false;
        return true;
    }

    bool Active() const noexcept { return Editing; }
    bool HasChanges() const noexcept { return Editing && Dirty; }

    const ControlProfile* Preview() const noexcept
    {
        return Editing ? &Working : nullptr;
    }

    bool SetName(std::string_view name) noexcept
    {
        if (!Editing || !Working.SetName(name))
        {
            return false;
        }
        Dirty = true;
        return true;
    }

    bool AddBinding(const ControlBinding& binding) noexcept
    {
        if (!Editing || !Working.Bindings.Insert(binding))
        {
            return false;
        }
        Dirty = true;
        return true;
    }

    bool ReplaceBinding(
        std::size_t index, const ControlBinding& binding) noexcept
    {
        if (!Editing || !Working.Bindings.Replace(index, binding))
        {
            return false;
        }
        Dirty = true;
        return true;
    }

    bool RemoveBinding(std::size_t index) noexcept
    {
        if (!Editing || !Working.Bindings.Erase(index))
        {
            return false;
        }
        Dirty = true;
        return true;
    }

    bool SetSteeringCalibration(const AxisCalibration& calibration) noexcept
    {
        if (!Editing || !calibration.Valid())
        {
            return false;
        }
        Working.Steering = calibration;
        Dirty = true;
        return true;
    }

    bool SetThrottleCalibration(
        const TriggerCalibration& calibration) noexcept
    {
        if (!Editing || !calibration.Valid())
        {
            return false;
        }
        Working.Throttle = calibration;
        Dirty = true;
        return true;
    }

    bool SetBrakeCalibration(
        const TriggerCalibration& calibration) noexcept
    {
        if (!Editing || !calibration.Valid())
        {
            return false;
        }
        Working.Brake = calibration;
        Dirty = true;
        return true;
    }

    bool SetAccessibility(
        const AccessibilityPreferences& preferences) noexcept
    {
        if (!Editing || !preferences.Valid())
        {
            return false;
        }
        Working.Accessibility = preferences;
        Dirty = true;
        return true;
    }

    bool SetPreferredDevice(InputDeviceKind device) noexcept
    {
        if (!Editing || !ValidInputDevice(device))
        {
            return false;
        }
        Working.PreferredDevice = device;
        Dirty = true;
        return true;
    }

    BindingConflictReport CurrentConflicts() const noexcept
    {
        return Editing
            ? DetectBindingConflicts(Working.Bindings)
            : BindingConflictReport{};
    }

    ControlProfileValidationReport Validate(
        ControlProfileValidationPolicy policy = {}) const noexcept
    {
        return Editing
            ? ValidateControlProfile(Working, policy)
            : ControlProfileValidationReport{};
    }

    bool Commit(
        ControlProfile& destination,
        ControlProfileValidationPolicy policy = {}) noexcept
    {
        if (!Editing || !Dirty ||
            !SameControlProfileIdentity(Original, destination) ||
            destination.Revision != Original.Revision)
        {
            return false;
        }
        ControlProfile candidate = Working;
        candidate.Revision = destination.Revision;
        candidate.BumpRevision();
        if (candidate.Revision == destination.Revision ||
            !ValidateControlProfile(candidate, policy).Valid())
        {
            return false;
        }
        destination = candidate;
        Original = destination;
        Working = destination;
        Dirty = false;
        return true;
    }

    void Cancel() noexcept
    {
        if (Editing)
        {
            Working = Original;
            Dirty = false;
        }
    }

private:
    ControlProfile Original{};
    ControlProfile Working{};
    bool Editing = false;
    bool Dirty = false;
};
} // namespace latebrake
