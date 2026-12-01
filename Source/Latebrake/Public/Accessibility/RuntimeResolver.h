#pragma once

#include "Accessibility/AssistedInputPolicy.h"
#include "Accessibility/AxisCalibration.h"
#include "Accessibility/ControlProfile.h"
#include "Accessibility/DeviceTracker.h"
#include "Accessibility/ProfileValidation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace latebrake::accessibility
{
struct RawSignal final
{
    SignalId id{};
    double value = 0.0;
    bool pressed = false;
    double timestampSeconds = 0.0;
    std::uint64_t deviceToken = 0;

    bool Valid() const noexcept
    {
        return id.Valid() &&
               std::isfinite(value) &&
               value >= -1.0 &&
               value <= 1.0 &&
               std::isfinite(timestampSeconds) &&
               timestampSeconds >= 0.0 &&
               deviceToken != 0;
    }
};

struct ActionValue final
{
    ControlAction action = ControlAction::None;
    double analog = 0.0;
    bool active = false;
    std::uint64_t sourceDeviceToken = 0;
    InputDeviceKind sourceDevice = InputDeviceKind::Unknown;
    double timestampSeconds = 0.0;

    bool Valid() const noexcept
    {
        return action != ControlAction::None &&
               action != ControlAction::Count &&
               std::isfinite(analog) &&
               analog >= -1.0 &&
               analog <= 1.0 &&
               sourceDeviceToken != 0 &&
               sourceDevice != InputDeviceKind::Unknown &&
               std::isfinite(timestampSeconds) &&
               timestampSeconds >= 0.0;
    }
};

struct RuntimeActionSet final
{
    static constexpr std::size_t Capacity =
        static_cast<std::size_t>(ControlAction::Count);
    std::array<ActionValue, Capacity> values{};

    const ActionValue* Get(ControlAction action) const noexcept
    {
        const auto index = static_cast<std::size_t>(action);
        if (index == 0 || index >= values.size())
        {
            return nullptr;
        }
        return values[index].action == action ? &values[index] : nullptr;
    }

    void Clear() noexcept
    {
        values = {};
    }

    void Store(const ActionValue& value) noexcept
    {
        if (!value.Valid())
        {
            return;
        }
        values[static_cast<std::size_t>(value.action)] = value;
    }
};

inline const AxisCalibration* CalibrationForAction(
    const ControlProfile& profile,
    InputDeviceKind device,
    ControlAction action) noexcept
{
    const auto* calibration = profile.Calibration(device);
    if (!calibration)
    {
        return nullptr;
    }
    switch (action)
    {
        case ControlAction::Steer:
            return calibration->hasSteering ? &calibration->steering : nullptr;
        case ControlAction::Throttle:
            return calibration->hasThrottle ? &calibration->throttle : nullptr;
        case ControlAction::Brake:
            return calibration->hasBrake ? &calibration->brake : nullptr;
        default:
            return nullptr;
    }
}

inline double ResolveBindingValue(
    const RawSignal& raw,
    const ControlBinding& binding,
    const ControlProfile& profile) noexcept
{
    if (!raw.Valid() || !binding.Valid() || !(raw.id == binding.signal))
    {
        return 0.0;
    }

    double value = 0.0;
    if (binding.signal.kind == InputSignalKind::Axis)
    {
        if (const auto* calibration = CalibrationForAction(
                profile, binding.signal.device, binding.action))
        {
            value = CalibratedAxis(raw.value, *calibration);
        }
        else
        {
            value = std::clamp(raw.value, -1.0, 1.0);
        }
    }
    else
    {
        value = raw.pressed ? 1.0 : 0.0;
    }

    if (binding.inverted)
    {
        value = -value;
    }
    value *= binding.scale;
    return std::clamp(value, -1.0, 1.0);
}

class ControlRuntimeResolver final
{
public:
    void Reset() noexcept
    {
        actions_.Clear();
        tracker_.Reset();
        profileRevision_ = 0;
        context_ = BindingContext::Driving;
        focus_ = true;
        lastTimestampSeconds_ = 0.0;
    }

    bool BindProfile(const ControlProfile& profile) noexcept
    {
        if (!CanActivateProfile(profile))
        {
            return false;
        }
        profile_ = profile;
        profileRevision_ = profile.revision;
        actions_.Clear();
        return true;
    }

    void SetContext(BindingContext context) noexcept
    {
        if (context_ != context)
        {
            context_ = context;
            actions_.Clear();
        }
    }

    void SetFocus(bool focus) noexcept
    {
        focus_ = focus;
        tracker_.SetFocus(focus);
        if (!focus)
        {
            actions_.Clear();
        }
    }

    bool HasProfile() const noexcept
    {
        return profileRevision_ != 0;
    }

    bool Observe(const RawSignal& raw) noexcept
    {
        if (!HasProfile() ||
            !focus_ ||
            !raw.Valid() ||
            raw.timestampSeconds < lastTimestampSeconds_)
        {
            return false;
        }

        const DeviceObservation device{
            raw.deviceToken,
            raw.id.device,
            raw.timestampSeconds,
            std::max(std::abs(raw.value), raw.pressed ? 1.0 : 0.0),
            true,
        };
        const auto selection = tracker_.Observe(device);
        if (!selection.valid)
        {
            return false;
        }
        lastTimestampSeconds_ = raw.timestampSeconds;

        bool matched = false;
        for (std::size_t i = 0; i < profile_.bindings.Size(); ++i)
        {
            const auto* binding = profile_.bindings.At(i);
            if (!binding ||
                !(binding->signal == raw.id) ||
                !ContextsOverlap(binding->context, context_))
            {
                continue;
            }
            matched = true;
            const double value = ResolveBindingValue(raw, *binding, profile_);
            ActionValue action;
            action.action = binding->action;
            action.analog = value;
            action.active =
                binding->signal.kind == InputSignalKind::Axis
                    ? std::abs(value) > 1e-6
                    : raw.pressed;
            action.sourceDeviceToken = raw.deviceToken;
            action.sourceDevice = raw.id.device;
            action.timestampSeconds = raw.timestampSeconds;
            actions_.Store(action);
        }
        return matched;
    }

    void DisconnectDevice(
        std::uint64_t token,
        InputDeviceKind kind,
        double timestampSeconds) noexcept
    {
        if (token == 0 ||
            kind == InputDeviceKind::Unknown ||
            !std::isfinite(timestampSeconds) ||
            timestampSeconds < lastTimestampSeconds_)
        {
            return;
        }
        tracker_.Observe({
            token,
            kind,
            timestampSeconds,
            0.0,
            false,
        });
        for (auto& action : actions_.values)
        {
            if (action.sourceDeviceToken == token)
            {
                action = {};
            }
        }
        lastTimestampSeconds_ = timestampSeconds;
    }

    const RuntimeActionSet& Actions() const noexcept { return actions_; }
    const InputDeviceTracker& Devices() const noexcept { return tracker_; }
    std::uint64_t ProfileRevision() const noexcept { return profileRevision_; }
    BindingContext Context() const noexcept { return context_; }

    DriverCommand DriverCommandFromActions() const noexcept
    {
        DriverCommand command;
        if (const auto* value = actions_.Get(ControlAction::Steer))
        {
            command.steering = value->active ? value->analog : 0.0;
        }
        if (const auto* value = actions_.Get(ControlAction::Throttle))
        {
            command.throttle = value->active
                ? std::clamp(value->analog, 0.0, 1.0)
                : 0.0;
        }
        if (const auto* value = actions_.Get(ControlAction::Brake))
        {
            command.brake = value->active
                ? std::clamp(value->analog, 0.0, 1.0)
                : 0.0;
        }
        if (const auto* value = actions_.Get(ControlAction::Handbrake))
        {
            command.handbrake = value->active;
        }
        return command;
    }

private:
    ControlProfile profile_{};
    RuntimeActionSet actions_{};
    InputDeviceTracker tracker_{};
    std::uint64_t profileRevision_ = 0;
    BindingContext context_ = BindingContext::Driving;
    bool focus_ = true;
    double lastTimestampSeconds_ = 0.0;
};
} // namespace latebrake::accessibility
