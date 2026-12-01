#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace latebrake
{
// Engine-independent vocabulary for human control configuration. Numeric
// control codes are adapter-owned; this layer never knows Unreal key names,
// platform HID handles, window focus objects, or device APIs.
enum class InputDeviceKind : std::uint8_t
{
    Unknown,
    KeyboardMouse,
    Gamepad,
    Touch
};

enum class InputSignalKind : std::uint8_t
{
    Unknown,
    Button,
    Axis1D
};

enum class InputAction : std::uint8_t
{
    Steer,
    Throttle,
    Brake,
    Handbrake,
    Nitro,
    Recover,
    Restart,
    Pause,
    CameraNext,
    LookBack,
    GhostToggle,
    MenuNext,
    MenuPrevious,
    MenuConfirm,
    MenuBack,
    GarageNextVehicle,
    GaragePreviousVehicle,
    GarageBuy,
    GarageEquip,
    AccessibilityMenu,
    Count
};

inline constexpr std::size_t InputActionCount =
    static_cast<std::size_t>(InputAction::Count);

struct InputActionTraits final
{
    InputAction Action = InputAction::Steer;
    std::string_view Name{};
    bool Driving = false;
    bool Menu = false;
    bool RequiresAxis = false;
    bool Repeatable = false;
    bool ToggleAllowed = false;
    bool SafetyCriticalRelease = false;
    bool RequiredForDriving = false;
    bool RequiredForMenus = false;
};

inline constexpr std::array<InputActionTraits, InputActionCount>
InputActionCatalog{{
    {InputAction::Steer, "Steer", true, false, true, false, false, true, true, false},
    {InputAction::Throttle, "Throttle", true, false, true, false, false, true, true, false},
    {InputAction::Brake, "Brake", true, false, true, false, false, true, true, false},
    {InputAction::Handbrake, "Handbrake", true, false, false, false, false, true, false, false},
    {InputAction::Nitro, "Nitro", true, false, false, false, false, true, false, false},
    {InputAction::Recover, "Recover", true, false, false, false, false, true, false, false},
    {InputAction::Restart, "Restart", true, false, false, false, false, true, false, false},
    {InputAction::Pause, "Pause", true, true, false, false, true, true, false, true},
    {InputAction::CameraNext, "CameraNext", true, false, false, false, true, false, false, false},
    {InputAction::LookBack, "LookBack", true, false, false, false, true, true, false, false},
    {InputAction::GhostToggle, "GhostToggle", true, false, false, false, true, false, false, false},
    {InputAction::MenuNext, "MenuNext", false, true, false, true, false, false, false, true},
    {InputAction::MenuPrevious, "MenuPrevious", false, true, false, true, false, false, false, true},
    {InputAction::MenuConfirm, "MenuConfirm", false, true, false, false, false, true, false, true},
    {InputAction::MenuBack, "MenuBack", false, true, false, false, false, true, false, true},
    {InputAction::GarageNextVehicle, "GarageNextVehicle", false, true, false, true, false, false, false, false},
    {InputAction::GaragePreviousVehicle, "GaragePreviousVehicle", false, true, false, true, false, false, false, false},
    {InputAction::GarageBuy, "GarageBuy", false, true, false, false, false, true, false, false},
    {InputAction::GarageEquip, "GarageEquip", false, true, false, false, false, true, false, false},
    {InputAction::AccessibilityMenu, "AccessibilityMenu", false, true, false, false, true, false, false, false},
}};

inline constexpr const InputActionTraits& TraitsFor(InputAction action) noexcept
{
    const auto index = static_cast<std::size_t>(action);
    return index < InputActionCatalog.size()
        ? InputActionCatalog[index]
        : InputActionCatalog[0];
}

inline constexpr bool ValidInputAction(InputAction action) noexcept
{
    return static_cast<std::size_t>(action) < InputActionCount;
}

inline constexpr bool ValidInputDevice(InputDeviceKind device) noexcept
{
    return device == InputDeviceKind::KeyboardMouse ||
           device == InputDeviceKind::Gamepad ||
           device == InputDeviceKind::Touch;
}

inline constexpr bool ValidInputSignal(InputSignalKind signal) noexcept
{
    return signal == InputSignalKind::Button ||
           signal == InputSignalKind::Axis1D;
}

// Adapter-visible numeric control identity. Code zero is reserved as
// "unbound"; platform adapters may choose any stable nonzero mapping.
struct PhysicalInputControl final
{
    InputDeviceKind Device = InputDeviceKind::Unknown;
    InputSignalKind Signal = InputSignalKind::Unknown;
    std::uint16_t Code = 0;
    std::uint8_t ModifierMask = 0;

    bool Valid() const noexcept
    {
        return ValidInputDevice(Device) && ValidInputSignal(Signal) && Code != 0;
    }

    bool SameControl(const PhysicalInputControl& other) const noexcept
    {
        return Device == other.Device &&
               Signal == other.Signal &&
               Code == other.Code &&
               ModifierMask == other.ModifierMask;
    }
};

// Raw human-input event after a platform adapter has translated its own key
// object into stable numeric control identity. It carries no gameplay
// authority; consumers still need race/menu/focus admission.
struct PortableInputEvent final
{
    PhysicalInputControl Control{};
    std::uint64_t Sequence = 0;
    double MonotonicSeconds = 0.0;
    double Value = 0.0;
    bool Pressed = false;
    bool RepeatedByPlatform = false;

    bool Valid() const noexcept
    {
        if (!Control.Valid() || Sequence == 0 ||
            !std::isfinite(MonotonicSeconds) || MonotonicSeconds < 0.0 ||
            !std::isfinite(Value) || Value < -1.0 || Value > 1.0)
        {
            return false;
        }
        if (Control.Signal == InputSignalKind::Button &&
            Value != 0.0 && Value != 1.0)
        {
            return false;
        }
        return true;
    }

    bool Neutral() const noexcept
    {
        return Valid() && !Pressed && std::abs(Value) <= 1.0e-9;
    }
};

enum class InputContext : std::uint8_t
{
    None,
    Driving,
    Menu,
    Garage,
    Results
};

inline constexpr bool ActionAllowedInContext(
    InputAction action, InputContext context) noexcept
{
    if (!ValidInputAction(action))
    {
        return false;
    }
    const auto& traits = TraitsFor(action);
    switch (context)
    {
        case InputContext::Driving:
            return traits.Driving;
        case InputContext::Menu:
            return traits.Menu;
        case InputContext::Garage:
            return traits.Menu;
        case InputContext::Results:
            return traits.Menu || action == InputAction::Restart ||
                   action == InputAction::CameraNext;
        case InputContext::None:
        default:
            return false;
    }
}

inline constexpr bool DeviceSupportsAnalog(InputDeviceKind device) noexcept
{
    return device == InputDeviceKind::Gamepad ||
           device == InputDeviceKind::Touch ||
           device == InputDeviceKind::KeyboardMouse;
}

inline constexpr std::string_view InputDeviceName(InputDeviceKind device) noexcept
{
    switch (device)
    {
        case InputDeviceKind::KeyboardMouse: return "KeyboardMouse";
        case InputDeviceKind::Gamepad: return "Gamepad";
        case InputDeviceKind::Touch: return "Touch";
        default: return "Unknown";
    }
}

inline constexpr std::string_view InputActionName(InputAction action) noexcept
{
    return ValidInputAction(action) ? TraitsFor(action).Name : std::string_view{"Invalid"};
}
} // namespace latebrake
