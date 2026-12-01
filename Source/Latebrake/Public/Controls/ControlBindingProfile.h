#pragma once

#include "Controls/ControlTypes.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace latebrake::controls
{
struct BindingProfileAudit final
{
    std::size_t BindingCount = 0;
    std::size_t EnabledCount = 0;
    std::size_t PrimaryCount = 0;
    std::size_t AnalogCount = 0;
    std::size_t DuplicateExactBindings = 0;
    std::size_t CrossActionConflicts = 0;
    std::size_t MissingRequiredActions = 0;
    std::size_t ReservedControls = 0;
    bool HasDrivingSet = false;
    bool HasMenuSet = false;
    bool HasEmergencyBrake = false;
    bool HasPause = false;
    bool HasMenuBack = false;
    bool Valid = false;
};

class ControlBindingProfile final
{
public:
    ControlBindingProfile() = default;

    [[nodiscard]] const ProfileIdentity& Identity() const noexcept { return Identity_; }
    [[nodiscard]] std::size_t Size() const noexcept { return Count_; }
    [[nodiscard]] std::uint64_t Revision() const noexcept { return Identity_.Revision; }

    [[nodiscard]] bool SetIdentity(ProfileIdentity identity) noexcept
    {
        if (!identity.Valid()) return false;
        Identity_ = std::move(identity);
        return true;
    }

    void Clear() noexcept
    {
        Bindings_ = {};
        Count_ = 0;
        ++Identity_.Revision;
    }

    [[nodiscard]] const ActionBinding* At(std::size_t index) const noexcept
    {
        return index < Count_ ? &Bindings_[index] : nullptr;
    }

    [[nodiscard]] ActionBinding* At(std::size_t index) noexcept
    {
        return index < Count_ ? &Bindings_[index] : nullptr;
    }

    [[nodiscard]] std::optional<std::size_t> Find(ControlAction action,
                                                  bool primaryOnly = false) const noexcept
    {
        for (std::size_t i = 0; i < Count_; ++i)
        {
            if (Bindings_[i].Action == action && (!primaryOnly || Bindings_[i].Primary))
                return i;
        }
        return std::nullopt;
    }

    [[nodiscard]] std::optional<std::size_t> Find(ControlAction action,
                                                  const PhysicalControl& control) const noexcept
    {
        for (std::size_t i = 0; i < Count_; ++i)
            if (Bindings_[i].Action == action && Bindings_[i].Control == control) return i;
        return std::nullopt;
    }

    [[nodiscard]] bool Add(ActionBinding binding) noexcept
    {
        if (!binding.Valid() || Count_ >= MaximumBindings) return false;
        if (Find(binding.Action, binding.Control).has_value()) return false;
        if (binding.Primary)
        {
            for (std::size_t i = 0; i < Count_; ++i)
                if (Bindings_[i].Action == binding.Action && Bindings_[i].Primary)
                    Bindings_[i].Primary = false;
        }
        Bindings_[Count_++] = binding;
        ++Identity_.Revision;
        return true;
    }

    [[nodiscard]] bool Replace(std::size_t index, ActionBinding binding) noexcept
    {
        if (index >= Count_ || !binding.Valid()) return false;
        for (std::size_t i = 0; i < Count_; ++i)
        {
            if (i == index) continue;
            if (Bindings_[i].Action == binding.Action && Bindings_[i].Control == binding.Control)
                return false;
        }
        if (binding.Primary)
        {
            for (std::size_t i = 0; i < Count_; ++i)
                if (i != index && Bindings_[i].Action == binding.Action && Bindings_[i].Primary)
                    Bindings_[i].Primary = false;
        }
        Bindings_[index] = binding;
        ++Identity_.Revision;
        return true;
    }

    [[nodiscard]] bool Remove(std::size_t index) noexcept
    {
        if (index >= Count_) return false;
        const ControlAction action = Bindings_[index].Action;
        const bool removedPrimary = Bindings_[index].Primary;
        for (std::size_t i = index + 1; i < Count_; ++i)
            Bindings_[i - 1] = Bindings_[i];
        Bindings_[--Count_] = {};
        if (removedPrimary)
        {
            for (std::size_t i = 0; i < Count_; ++i)
                if (Bindings_[i].Action == action)
                {
                    Bindings_[i].Primary = true;
                    break;
                }
        }
        ++Identity_.Revision;
        return true;
    }

    [[nodiscard]] bool SetEnabled(std::size_t index, bool enabled) noexcept
    {
        if (index >= Count_) return false;
        if (Bindings_[index].Enabled == enabled) return true;
        Bindings_[index].Enabled = enabled;
        ++Identity_.Revision;
        return true;
    }

    [[nodiscard]] bool MakePrimary(std::size_t index) noexcept
    {
        if (index >= Count_ || !Bindings_[index].Enabled) return false;
        const auto action = Bindings_[index].Action;
        for (std::size_t i = 0; i < Count_; ++i)
            if (Bindings_[i].Action == action) Bindings_[i].Primary = i == index;
        ++Identity_.Revision;
        return true;
    }

    [[nodiscard]] std::size_t CountAction(ControlAction action) const noexcept
    {
        std::size_t count = 0;
        for (std::size_t i = 0; i < Count_; ++i)
            if (Bindings_[i].Action == action && Bindings_[i].Enabled) ++count;
        return count;
    }

    [[nodiscard]] std::size_t CountDevice(DeviceKind device) const noexcept
    {
        std::size_t count = 0;
        for (std::size_t i = 0; i < Count_; ++i)
            if (Bindings_[i].Control.Device == device && Bindings_[i].Enabled) ++count;
        return count;
    }

    [[nodiscard]] BindingProfileAudit Audit() const noexcept
    {
        BindingProfileAudit audit;
        audit.BindingCount = Count_;
        std::array<bool, static_cast<std::size_t>(ControlAction::Count)> present{};
        for (std::size_t i = 0; i < Count_; ++i)
        {
            const auto& a = Bindings_[i];
            if (!a.Valid()) return audit;
            if (!a.Enabled) continue;
            ++audit.EnabledCount;
            audit.PrimaryCount += a.Primary ? 1u : 0u;
            audit.AnalogCount += a.Control.IsAxis() ? 1u : 0u;
            present[static_cast<std::size_t>(a.Action)] = true;
            audit.ReservedControls += ReservedSystemControl(a.Control) ? 1u : 0u;
            for (std::size_t j = i + 1; j < Count_; ++j)
            {
                const auto& b = Bindings_[j];
                if (!b.Enabled || !b.Valid()) continue;
                if (a.Action == b.Action && a.Control == b.Control)
                    ++audit.DuplicateExactBindings;
                if (BindingConflict(a, b)) ++audit.CrossActionConflicts;
            }
        }
        const auto has = [&](ControlAction a) noexcept
        {
            return present[static_cast<std::size_t>(a)];
        };
        audit.HasDrivingSet = has(ControlAction::Steer) && has(ControlAction::Throttle) &&
                              has(ControlAction::Brake);
        audit.HasMenuSet = has(ControlAction::MenuUp) && has(ControlAction::MenuDown) &&
                           has(ControlAction::MenuLeft) && has(ControlAction::MenuRight) &&
                           has(ControlAction::MenuActivate) && has(ControlAction::MenuBack);
        audit.HasEmergencyBrake = has(ControlAction::Brake);
        audit.HasPause = has(ControlAction::Pause);
        audit.HasMenuBack = has(ControlAction::MenuBack);
        for (ControlAction required : {ControlAction::Steer, ControlAction::Throttle,
                                      ControlAction::Brake, ControlAction::Pause,
                                      ControlAction::MenuActivate, ControlAction::MenuBack})
            if (!has(required)) ++audit.MissingRequiredActions;
        audit.Valid = Identity_.Valid() && audit.BindingCount <= MaximumBindings &&
                      audit.EnabledCount > 0 && audit.DuplicateExactBindings == 0 &&
                      audit.ReservedControls == 0;
        return audit;
    }

    [[nodiscard]] bool ReadyForDriving() const noexcept
    {
        const auto audit = Audit();
        return audit.Valid && audit.HasDrivingSet && audit.HasEmergencyBrake &&
               audit.HasPause && audit.CrossActionConflicts == 0;
    }

    [[nodiscard]] bool ReadyForMenus() const noexcept
    {
        const auto audit = Audit();
        return audit.Valid && audit.HasMenuSet && audit.HasMenuBack &&
               audit.CrossActionConflicts == 0;
    }

    [[nodiscard]] const std::array<ActionBinding, MaximumBindings>& Raw() const noexcept
    {
        return Bindings_;
    }

private:
    ProfileIdentity Identity_{};
    std::array<ActionBinding, MaximumBindings> Bindings_{};
    std::size_t Count_ = 0;
};

inline PhysicalControl Key(std::uint16_t code) noexcept
{
    return {BindingKind::Key, code, 0, DeviceKind::KeyboardMouse};
}
inline PhysicalControl GamepadButton(std::uint16_t code) noexcept
{
    return {BindingKind::GamepadButton, code, 0, DeviceKind::Gamepad};
}
inline PhysicalControl GamepadAxis(std::uint16_t code, std::int8_t direction = 1) noexcept
{
    return {BindingKind::GamepadAxis, code, direction, DeviceKind::Gamepad};
}
inline PhysicalControl WheelAxis(std::uint16_t code, std::int8_t direction = 1) noexcept
{
    return {BindingKind::WheelAxis, code, direction, DeviceKind::SteeringWheel};
}
inline PhysicalControl WheelButton(std::uint16_t code) noexcept
{
    return {BindingKind::WheelButton, code, 0, DeviceKind::SteeringWheel};
}
inline PhysicalControl TouchRegion(std::uint16_t code) noexcept
{
    return {BindingKind::TouchRegion, code, 0, DeviceKind::Touch};
}

inline ActionBinding Digital(ControlAction action, PhysicalControl control,
                             bool primary = true,
                             BindingLayer layer = BindingLayer::Driving) noexcept
{
    ActionBinding binding;
    binding.Action = action;
    binding.Control = control;
    binding.Layer = layer == BindingLayer::Driving ? DefaultLayer(action) : layer;
    binding.Primary = primary;
    return binding;
}

inline ActionBinding Analog(ControlAction action, PhysicalControl control,
                            AxisSemantic semantic,
                            bool primary = true) noexcept
{
    ActionBinding binding;
    binding.Action = action;
    binding.Control = control;
    binding.Layer = DefaultLayer(action);
    binding.Axis = semantic;
    binding.Primary = primary;
    return binding;
}

inline ControlBindingProfile DefaultKeyboardProfile()
{
    ControlBindingProfile profile;
    ProfileIdentity identity;
    identity.Name = "Keyboard";
    (void)profile.SetIdentity(identity);
    (void)profile.Add(Digital(ControlAction::Steer, Key(65)));
    (void)profile.Add(Digital(ControlAction::Steer, Key(68), false));
    (void)profile.Add(Digital(ControlAction::Throttle, Key(87)));
    (void)profile.Add(Digital(ControlAction::Brake, Key(83)));
    (void)profile.Add(Digital(ControlAction::Handbrake, Key(32)));
    (void)profile.Add(Digital(ControlAction::ShiftUp, Key(69)));
    (void)profile.Add(Digital(ControlAction::ShiftDown, Key(81)));
    (void)profile.Add(Digital(ControlAction::Nitro, Key(16)));
    (void)profile.Add(Digital(ControlAction::Recover, Key(82)));
    (void)profile.Add(Digital(ControlAction::Restart, Key(84)));
    (void)profile.Add(Digital(ControlAction::Pause, Key(80), true, BindingLayer::Global));
    (void)profile.Add(Digital(ControlAction::MenuToggle, Key(27), true, BindingLayer::Global));
    (void)profile.Add(Digital(ControlAction::MenuUp, Key(38), true, BindingLayer::Menu));
    (void)profile.Add(Digital(ControlAction::MenuDown, Key(40), true, BindingLayer::Menu));
    (void)profile.Add(Digital(ControlAction::MenuLeft, Key(37), true, BindingLayer::Menu));
    (void)profile.Add(Digital(ControlAction::MenuRight, Key(39), true, BindingLayer::Menu));
    (void)profile.Add(Digital(ControlAction::MenuActivate, Key(13), true, BindingLayer::Menu));
    (void)profile.Add(Digital(ControlAction::MenuBack, Key(8), true, BindingLayer::Menu));
    return profile;
}

inline ControlBindingProfile DefaultGamepadProfile()
{
    ControlBindingProfile profile;
    ProfileIdentity identity;
    identity.Name = "Gamepad";
    (void)profile.SetIdentity(identity);
    (void)profile.Add(Analog(ControlAction::Steer, GamepadAxis(0, 1), AxisSemantic::Signed));
    (void)profile.Add(Analog(ControlAction::Throttle, GamepadAxis(5, 1), AxisSemantic::Trigger));
    (void)profile.Add(Analog(ControlAction::Brake, GamepadAxis(4, 1), AxisSemantic::Trigger));
    (void)profile.Add(Digital(ControlAction::Handbrake, GamepadButton(2)));
    (void)profile.Add(Digital(ControlAction::ShiftUp, GamepadButton(5)));
    (void)profile.Add(Digital(ControlAction::ShiftDown, GamepadButton(4)));
    (void)profile.Add(Digital(ControlAction::Nitro, GamepadButton(0)));
    (void)profile.Add(Digital(ControlAction::Recover, GamepadButton(3)));
    (void)profile.Add(Digital(ControlAction::Restart, GamepadButton(1)));
    (void)profile.Add(Digital(ControlAction::Pause, GamepadButton(9), true, BindingLayer::Global));
    (void)profile.Add(Digital(ControlAction::MenuUp, GamepadButton(10), true, BindingLayer::Menu));
    (void)profile.Add(Digital(ControlAction::MenuDown, GamepadButton(11), true, BindingLayer::Menu));
    (void)profile.Add(Digital(ControlAction::MenuLeft, GamepadButton(12), true, BindingLayer::Menu));
    (void)profile.Add(Digital(ControlAction::MenuRight, GamepadButton(13), true, BindingLayer::Menu));
    (void)profile.Add(Digital(ControlAction::MenuActivate, GamepadButton(0), true, BindingLayer::Menu));
    (void)profile.Add(Digital(ControlAction::MenuBack, GamepadButton(1), true, BindingLayer::Menu));
    return profile;
}

} // namespace latebrake::controls
