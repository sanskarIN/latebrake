#pragma once

#include "Accessibility/AccessibilityPreferences.h"
#include "Accessibility/ControlProfile.h"
#include "Accessibility/ProfileValidation.h"

#include <cstddef>
#include <string_view>

namespace latebrake::accessibility
{
enum class EditResult : std::uint8_t
{
    Applied,
    NoChange,
    InvalidValue,
    Conflict,
    CapacityExceeded,
};

class ControlProfileEditor final
{
public:
    bool Begin(const ControlProfile& source)
    {
        if (!CanActivateProfile(source))
        {
            return false;
        }
        original_ = source;
        staged_ = source;
        active_ = true;
        dirty_ = false;
        return true;
    }

    void Cancel() noexcept
    {
        original_ = {};
        staged_ = {};
        active_ = false;
        dirty_ = false;
    }

    bool Active() const noexcept { return active_; }
    bool Dirty() const noexcept { return active_ && dirty_; }

    const ControlProfile* Preview() const noexcept
    {
        return active_ ? &staged_ : nullptr;
    }

    EditResult Rename(std::string_view name)
    {
        if (!active_ || name == staged_.name)
        {
            return active_ ? EditResult::NoChange : EditResult::InvalidValue;
        }
        if (!staged_.SetName(name))
        {
            return EditResult::InvalidValue;
        }
        dirty_ = true;
        return EditResult::Applied;
    }

    EditResult AddBinding(const ControlBinding& binding) noexcept
    {
        if (!active_ || !binding.Valid())
        {
            return EditResult::InvalidValue;
        }
        if (staged_.bindings.Size() >= MaximumBindings)
        {
            return EditResult::CapacityExceeded;
        }
        if (staged_.bindings.ValidateCandidate(binding).HasConflict())
        {
            return EditResult::Conflict;
        }
        if (!staged_.AddBinding(binding))
        {
            return EditResult::InvalidValue;
        }
        dirty_ = true;
        return EditResult::Applied;
    }

    EditResult ReplaceBinding(
        std::size_t index,
        const ControlBinding& binding) noexcept
    {
        if (!active_ || !binding.Valid() || index >= staged_.bindings.Size())
        {
            return EditResult::InvalidValue;
        }
        const auto* current = staged_.bindings.At(index);
        if (current &&
            current->action == binding.action &&
            current->context == binding.context &&
            current->signal == binding.signal &&
            current->inverted == binding.inverted &&
            current->scale == binding.scale)
        {
            return EditResult::NoChange;
        }
        if (staged_.bindings.ValidateCandidate(binding, index).HasConflict())
        {
            return EditResult::Conflict;
        }
        if (!staged_.ReplaceBinding(index, binding))
        {
            return EditResult::InvalidValue;
        }
        dirty_ = true;
        return EditResult::Applied;
    }

    EditResult RemoveBinding(std::size_t index) noexcept
    {
        if (!active_ || index >= staged_.bindings.Size())
        {
            return EditResult::InvalidValue;
        }
        if (!staged_.RemoveBinding(index))
        {
            return EditResult::InvalidValue;
        }
        dirty_ = true;
        return EditResult::Applied;
    }

    EditResult SetCalibration(const DeviceCalibration& calibration) noexcept
    {
        if (!active_ || !calibration.Valid())
        {
            return EditResult::InvalidValue;
        }
        if (!staged_.SetCalibration(calibration))
        {
            return staged_.calibrationCount >= staged_.calibrations.size()
                ? EditResult::CapacityExceeded
                : EditResult::InvalidValue;
        }
        dirty_ = true;
        return EditResult::Applied;
    }

    EditResult SetHaptics(const HapticPreferences& preferences) noexcept
    {
        if (!active_ || !preferences.Valid())
        {
            return EditResult::InvalidValue;
        }
        staged_.haptics = preferences;
        staged_.TouchRevision();
        dirty_ = true;
        return EditResult::Applied;
    }

    EditResult SetReadability(const ReadabilityPreferences& preferences) noexcept
    {
        if (!active_ || !preferences.Valid())
        {
            return EditResult::InvalidValue;
        }
        staged_.readability = preferences;
        staged_.TouchRevision();
        dirty_ = true;
        return EditResult::Applied;
    }

    EditResult SetMotionComfort(const MotionComfortPreferences& preferences) noexcept
    {
        if (!active_ || !preferences.Valid())
        {
            return EditResult::InvalidValue;
        }
        staged_.motion = preferences;
        staged_.TouchRevision();
        dirty_ = true;
        return EditResult::Applied;
    }

    EditResult SetAssists(const AssistPreferences& preferences) noexcept
    {
        if (!active_ || !preferences.Valid())
        {
            return EditResult::InvalidValue;
        }
        staged_.assists = preferences;
        staged_.TouchRevision();
        dirty_ = true;
        return EditResult::Applied;
    }

    EditResult SetPreferredDevice(InputDeviceKind device) noexcept
    {
        if (!active_ || device == InputDeviceKind::Unknown)
        {
            return EditResult::InvalidValue;
        }
        if (staged_.preferredDevice == device)
        {
            return EditResult::NoChange;
        }
        staged_.preferredDevice = device;
        staged_.TouchRevision();
        dirty_ = true;
        return EditResult::Applied;
    }

    ProfileValidationReport Validate() const noexcept
    {
        return active_
            ? ValidateControlProfile(staged_)
            : ProfileValidationReport{};
    }

    bool Commit(ControlProfile& output)
    {
        if (!active_ || !dirty_ || !CanActivateProfile(staged_))
        {
            return false;
        }
        if (staged_.revision <= original_.revision)
        {
            staged_.revision = original_.revision + 1;
        }
        output = staged_;
        original_ = staged_;
        dirty_ = false;
        return true;
    }

private:
    ControlProfile original_{};
    ControlProfile staged_{};
    bool active_ = false;
    bool dirty_ = false;
};
} // namespace latebrake::accessibility
