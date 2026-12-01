#pragma once

#include "Input/InputTypes.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace latebrake
{
enum class DeviceHandoffReason : std::uint8_t
{
    None,
    InitialSelection,
    MeaningfulInput,
    PreferredDevice,
    ActiveDeviceDisconnected,
    FocusRestored
};

struct InputDeviceArbitrationConfig final
{
    double ActivityThreshold = 0.08;
    double SwitchCooldownSeconds = 0.35;
    double NeutralConfirmSeconds = 0.10;
    bool AutomaticSwitch = true;
    bool RequireNeutralBeforeSwitch = true;

    bool Valid() const noexcept
    {
        return std::isfinite(ActivityThreshold) &&
               ActivityThreshold >= 0.0 && ActivityThreshold <= 0.75 &&
               std::isfinite(SwitchCooldownSeconds) &&
               SwitchCooldownSeconds >= 0.0 && SwitchCooldownSeconds <= 5.0 &&
               std::isfinite(NeutralConfirmSeconds) &&
               NeutralConfirmSeconds >= 0.0 && NeutralConfirmSeconds <= 2.0;
    }
};

struct InputDeviceArbitrationReadout final
{
    InputDeviceKind Active = InputDeviceKind::Unknown;
    DeviceHandoffReason LastReason = DeviceHandoffReason::None;
    std::uint64_t AcceptedEvents = 0;
    std::uint64_t RejectedEvents = 0;
    std::uint64_t Switches = 0;
    double LastActivitySeconds = 0.0;
    bool Focused = true;
    bool WaitingForNeutral = false;
};

inline constexpr std::size_t InputDeviceSlots = 3;

inline constexpr std::size_t InputDeviceSlot(InputDeviceKind device) noexcept
{
    switch (device)
    {
        case InputDeviceKind::KeyboardMouse: return 0;
        case InputDeviceKind::Gamepad: return 1;
        case InputDeviceKind::Touch: return 2;
        default: return InputDeviceSlots;
    }
}

class InputDeviceArbitrator final
{
public:
    explicit InputDeviceArbitrator(
        InputDeviceArbitrationConfig config = {}) noexcept
        : Config(config.Valid() ? config : InputDeviceArbitrationConfig{})
    {
    }

    void Reset() noexcept
    {
        Connected = {};
        NeutralSince = {};
        State = {};
        LastSequence = 0;
    }

    bool Connect(InputDeviceKind device) noexcept
    {
        const auto slot = InputDeviceSlot(device);
        if (slot >= Connected.size())
        {
            return false;
        }
        Connected[slot] = true;
        if (State.Focused && State.Active == InputDeviceKind::Unknown)
        {
            Select(device, DeviceHandoffReason::InitialSelection, 0.0);
        }
        return true;
    }

    bool Disconnect(InputDeviceKind device, double nowSeconds) noexcept
    {
        const auto slot = InputDeviceSlot(device);
        if (slot >= Connected.size() || !std::isfinite(nowSeconds) ||
            nowSeconds < 0.0)
        {
            return false;
        }
        Connected[slot] = false;
        NeutralSince[slot] = 0.0;
        if (State.Active != device)
        {
            return true;
        }

        State.Active = InputDeviceKind::Unknown;
        State.WaitingForNeutral = false;
        for (const auto replacement : {
                 InputDeviceKind::KeyboardMouse,
                 InputDeviceKind::Gamepad,
                 InputDeviceKind::Touch})
        {
            if (IsConnected(replacement))
            {
                Select(
                    replacement,
                    DeviceHandoffReason::ActiveDeviceDisconnected,
                    nowSeconds);
                break;
            }
        }
        return true;
    }

    bool Prefer(InputDeviceKind device, double nowSeconds) noexcept
    {
        if (!ValidInputDevice(device) || !IsConnected(device) ||
            !std::isfinite(nowSeconds) || nowSeconds < 0.0 ||
            !State.Focused)
        {
            return false;
        }
        Select(device, DeviceHandoffReason::PreferredDevice, nowSeconds);
        return true;
    }

    void FocusLost() noexcept
    {
        State.Focused = false;
        State.WaitingForNeutral = true;
        NeutralSince = {};
    }

    void FocusRestored(double nowSeconds) noexcept
    {
        if (!std::isfinite(nowSeconds) || nowSeconds < 0.0)
        {
            return;
        }
        State.Focused = true;
        State.LastReason = DeviceHandoffReason::FocusRestored;
        State.LastActivitySeconds = nowSeconds;
        State.WaitingForNeutral = Config.RequireNeutralBeforeSwitch;
        NeutralSince = {};
    }

    bool Observe(const PortableInputEvent& event) noexcept
    {
        if (!event.Valid() || event.Sequence <= LastSequence)
        {
            Reject();
            return false;
        }
        LastSequence = event.Sequence;
        if (!State.Focused || !IsConnected(event.Control.Device))
        {
            Reject();
            return false;
        }

        const auto slot = InputDeviceSlot(event.Control.Device);
        const bool neutralBeforeEvent =
            NeutralRequirementMet(event.Control.Device, event.MonotonicSeconds);
        const bool neutralNow = EventNeutralEnough(event);
        if (neutralNow && NeutralSince[slot] == 0.0)
        {
            NeutralSince[slot] = event.MonotonicSeconds;
        }

        // Returning from an OS focus interruption must observe a continuous
        // neutral window before the previously active device can drive again.
        // A stale held throttle/button cannot resume competition.
        if (State.WaitingForNeutral &&
            event.Control.Device == State.Active &&
            Config.RequireNeutralBeforeSwitch)
        {
            if (neutralBeforeEvent)
            {
                State.WaitingForNeutral = false;
            }
            else if (!neutralNow)
            {
                NeutralSince[slot] = 0.0;
                Reject();
                return false;
            }
        }

        if (State.Active == InputDeviceKind::Unknown)
        {
            if (!Config.RequireNeutralBeforeSwitch ||
                neutralNow || neutralBeforeEvent)
            {
                Select(
                    event.Control.Device,
                    DeviceHandoffReason::InitialSelection,
                    event.MonotonicSeconds);
            }
        }
        else if (event.Control.Device != State.Active &&
                 Meaningful(event))
        {
            State.WaitingForNeutral = Config.RequireNeutralBeforeSwitch;
            if (!Config.AutomaticSwitch ||
                !CanSwitchTo(
                    event.Control.Device,
                    event.MonotonicSeconds,
                    neutralBeforeEvent))
            {
                NeutralSince[slot] = 0.0;
                Reject();
                return false;
            }
            Select(
                event.Control.Device,
                DeviceHandoffReason::MeaningfulInput,
                event.MonotonicSeconds);
        }

        if (!neutralNow)
        {
            NeutralSince[slot] = 0.0;
        }

        if (State.Active != event.Control.Device)
        {
            Reject();
            return false;
        }

        Accept(event.MonotonicSeconds);
        return true;
    }

    bool IsConnected(InputDeviceKind device) const noexcept
    {
        const auto slot = InputDeviceSlot(device);
        return slot < Connected.size() && Connected[slot];
    }

    InputDeviceArbitrationReadout Readout() const noexcept
    {
        return State;
    }

private:
    bool EventNeutralEnough(const PortableInputEvent& event) const noexcept
    {
        if (event.Control.Signal == InputSignalKind::Button)
        {
            return !event.Pressed && event.Value == 0.0;
        }
        return std::abs(event.Value) <= Config.ActivityThreshold;
    }

    bool Meaningful(const PortableInputEvent& event) const noexcept
    {
        if (event.RepeatedByPlatform)
        {
            return false;
        }
        if (event.Control.Signal == InputSignalKind::Button)
        {
            return event.Pressed;
        }
        return std::abs(event.Value) > Config.ActivityThreshold;
    }

    bool NeutralRequirementMet(
        InputDeviceKind device, double nowSeconds) const noexcept
    {
        if (!Config.RequireNeutralBeforeSwitch)
        {
            return true;
        }
        const auto slot = InputDeviceSlot(device);
        if (slot >= NeutralSince.size() || NeutralSince[slot] == 0.0)
        {
            return false;
        }
        return nowSeconds >= NeutralSince[slot] &&
               nowSeconds - NeutralSince[slot] >=
                   Config.NeutralConfirmSeconds;
    }

    bool CanSwitchTo(
        InputDeviceKind device,
        double nowSeconds,
        bool neutralWitness) const noexcept
    {
        if (!IsConnected(device))
        {
            return false;
        }
        if (State.Switches != 0 &&
            nowSeconds < State.LastActivitySeconds +
                             Config.SwitchCooldownSeconds)
        {
            return false;
        }
        return !Config.RequireNeutralBeforeSwitch || neutralWitness;
    }

    void Select(
        InputDeviceKind device,
        DeviceHandoffReason reason,
        double nowSeconds) noexcept
    {
        if (State.Active != device && State.Active != InputDeviceKind::Unknown)
        {
            if (State.Switches != std::numeric_limits<std::uint64_t>::max())
            {
                ++State.Switches;
            }
        }
        State.Active = device;
        State.LastReason = reason;
        State.LastActivitySeconds = nowSeconds;
        State.WaitingForNeutral = false;
    }

    void Accept(double nowSeconds) noexcept
    {
        if (State.AcceptedEvents != std::numeric_limits<std::uint64_t>::max())
        {
            ++State.AcceptedEvents;
        }
        State.LastActivitySeconds = nowSeconds;
    }

    void Reject() noexcept
    {
        if (State.RejectedEvents != std::numeric_limits<std::uint64_t>::max())
        {
            ++State.RejectedEvents;
        }
    }

    InputDeviceArbitrationConfig Config{};
    std::array<bool, InputDeviceSlots> Connected{};
    std::array<double, InputDeviceSlots> NeutralSince{};
    InputDeviceArbitrationReadout State{};
    std::uint64_t LastSequence = 0;
};
} // namespace latebrake
