#pragma once

#include "Input/ControlPresetCatalog.h"
#include "Input/InputTypes.h"

#include <cstdint>
#include <string_view>

namespace input_test
{
using namespace latebrake;

inline DefaultControlLayout Layout() noexcept
{
    DefaultControlLayout layout;
    layout.KeyboardSteerLeft =
        ButtonControl(InputDeviceKind::KeyboardMouse, 1);
    layout.KeyboardSteerRight =
        ButtonControl(InputDeviceKind::KeyboardMouse, 2);
    layout.KeyboardThrottle =
        ButtonControl(InputDeviceKind::KeyboardMouse, 3);
    layout.KeyboardBrake =
        ButtonControl(InputDeviceKind::KeyboardMouse, 4);
    layout.KeyboardPause =
        ButtonControl(InputDeviceKind::KeyboardMouse, 5);
    layout.KeyboardMenuNext =
        ButtonControl(InputDeviceKind::KeyboardMouse, 6);
    layout.KeyboardMenuPrevious =
        ButtonControl(InputDeviceKind::KeyboardMouse, 7);
    layout.KeyboardMenuConfirm =
        ButtonControl(InputDeviceKind::KeyboardMouse, 8);
    layout.KeyboardMenuBack =
        ButtonControl(InputDeviceKind::KeyboardMouse, 9);

    layout.GamepadSteer =
        AxisControl(InputDeviceKind::Gamepad, 100);
    layout.GamepadThrottle =
        AxisControl(InputDeviceKind::Gamepad, 101);
    layout.GamepadBrake =
        AxisControl(InputDeviceKind::Gamepad, 102);
    layout.GamepadPause =
        ButtonControl(InputDeviceKind::Gamepad, 110);
    layout.GamepadMenuNext =
        ButtonControl(InputDeviceKind::Gamepad, 111);
    layout.GamepadMenuPrevious =
        ButtonControl(InputDeviceKind::Gamepad, 112);
    layout.GamepadMenuConfirm =
        ButtonControl(InputDeviceKind::Gamepad, 113);
    layout.GamepadMenuBack =
        ButtonControl(InputDeviceKind::Gamepad, 114);
    return layout;
}

inline ControlProfile Profile(
    std::uint64_t id = 17,
    std::string_view name = "Default controls") noexcept
{
    return BuildDefaultControlProfile(id, name, Layout());
}

inline PortableInputEvent Event(
    PhysicalInputControl control,
    std::uint64_t sequence,
    double seconds,
    double value,
    bool pressed,
    bool repeated = false) noexcept
{
    PortableInputEvent event;
    event.Control = control;
    event.Sequence = sequence;
    event.MonotonicSeconds = seconds;
    event.Value = value;
    event.Pressed = pressed;
    event.RepeatedByPlatform = repeated;
    return event;
}
} // namespace input_test
