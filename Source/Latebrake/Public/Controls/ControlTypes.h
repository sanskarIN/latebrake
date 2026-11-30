#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

namespace latebrake::controls
{
inline constexpr double ControlEpsilon = 1.0e-9;
inline constexpr std::size_t MaximumBindings = 96;
inline constexpr std::size_t MaximumActions = 48;
inline constexpr std::size_t MaximumDevices = 12;
inline constexpr std::size_t MaximumAxesPerDevice = 16;
inline constexpr std::size_t MaximumButtonsPerDevice = 64;
inline constexpr std::size_t MaximumProfileNameBytes = 48;
inline constexpr std::uint32_t CurrentControlProfileVersion = 3;

inline bool Finite(double value) noexcept
{
    return std::isfinite(value);
}

inline double Clamp01(double value) noexcept
{
    if (!Finite(value)) return 0.0;
    return std::clamp(value, 0.0, 1.0);
}

inline double ClampSigned(double value) noexcept
{
    if (!Finite(value)) return 0.0;
    return std::clamp(value, -1.0, 1.0);
}

inline bool Approx(double a, double b, double tolerance = 1.0e-9) noexcept
{
    return Finite(a) && Finite(b) && Finite(tolerance) && tolerance >= 0.0 &&
           std::abs(a - b) <= tolerance;
}

enum class DeviceKind : std::uint8_t
{
    Unknown,
    KeyboardMouse,
    Gamepad,
    SteeringWheel,
    Touch,
    AccessibilityController
};

enum class ControlAction : std::uint8_t
{
    None,
    Steer,
    Throttle,
    Brake,
    Handbrake,
    ShiftUp,
    ShiftDown,
    Clutch,
    Nitro,
    Recover,
    Restart,
    Pause,
    MenuToggle,
    CameraNext,
    CameraPrevious,
    LookBack,
    Horn,
    GarageActivate,
    GarageNext,
    GaragePrevious,
    MenuUp,
    MenuDown,
    MenuLeft,
    MenuRight,
    MenuActivate,
    MenuBack,
    TelemetryToggle,
    ReplayPlayPause,
    ReplayNext,
    ReplayPrevious,
    ReplayHighlight,
    Count
};

enum class BindingKind : std::uint8_t
{
    None,
    Key,
    MouseButton,
    MouseAxis,
    GamepadButton,
    GamepadAxis,
    WheelButton,
    WheelAxis,
    TouchRegion
};

enum class AxisSemantic : std::uint8_t
{
    None,
    Signed,
    PositiveOnly,
    NegativeOnly,
    Trigger,
    WheelPedal
};

enum class BindingLayer : std::uint8_t
{
    Driving,
    Menu,
    Garage,
    Replay,
    Global
};

enum class InputEdge : std::uint8_t
{
    None,
    Pressed,
    Released,
    Repeat,
    Analog
};

enum class ConflictSeverity : std::uint8_t
{
    None,
    Informational,
    Recoverable,
    Blocking
};

enum class RebindDisposition : std::uint8_t
{
    NoChange,
    Applied,
    Swapped,
    Replaced,
    RejectedConflict,
    RejectedReserved,
    RejectedInvalid
};

enum class CurveKind : std::uint8_t
{
    Linear,
    Expo,
    SmoothStep,
    Progressive,
    CustomCubic
};

enum class DeviceConnectionState : std::uint8_t
{
    Unknown,
    Connected,
    Disconnected,
    Suspended
};

enum class ArbitrationReason : std::uint8_t
{
    None,
    PrimaryDevice,
    FreshActivity,
    HeldAxis,
    SafetyOverride,
    MenuOwnership,
    TouchOwnership,
    FocusSuspended,
    Ambiguous
};

enum class AccessibilityPreset : std::uint8_t
{
    Custom,
    Default,
    ReducedMotion,
    HighReadability,
    OneHanded,
    LowDexterity,
    ReducedRumble
};

struct DeviceId final
{
    DeviceKind Kind = DeviceKind::Unknown;
    std::uint64_t StableId = 0;
    std::uint32_t Generation = 0;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Kind != DeviceKind::Unknown && StableId != 0 && Generation != 0;
    }

    friend bool operator==(const DeviceId&, const DeviceId&) = default;
};

struct PhysicalControl final
{
    BindingKind Kind = BindingKind::None;
    std::uint16_t Code = 0;
    std::int8_t Direction = 0;
    DeviceKind Device = DeviceKind::Unknown;

    [[nodiscard]] bool Valid() const noexcept
    {
        if (Kind == BindingKind::None || Device == DeviceKind::Unknown) return false;
        if (Direction < -1 || Direction > 1) return false;
        switch (Kind)
        {
        case BindingKind::MouseAxis:
        case BindingKind::GamepadAxis:
        case BindingKind::WheelAxis:
            return Direction != 0;
        default:
            return Direction == 0;
        }
    }

    [[nodiscard]] bool IsAxis() const noexcept
    {
        return Kind == BindingKind::MouseAxis || Kind == BindingKind::GamepadAxis ||
               Kind == BindingKind::WheelAxis;
    }

    friend bool operator==(const PhysicalControl&, const PhysicalControl&) = default;
};

struct ActionBinding final
{
    ControlAction Action = ControlAction::None;
    PhysicalControl Control{};
    BindingLayer Layer = BindingLayer::Driving;
    AxisSemantic Axis = AxisSemantic::None;
    bool Primary = true;
    bool Enabled = true;
    bool ConsumesInput = true;

    [[nodiscard]] bool Valid() const noexcept
    {
        if (Action == ControlAction::None || Action >= ControlAction::Count || !Control.Valid())
            return false;
        if (Control.IsAxis())
            return Axis != AxisSemantic::None;
        return Axis == AxisSemantic::None;
    }
};

inline constexpr bool ActionIsAnalog(ControlAction action) noexcept
{
    return action == ControlAction::Steer || action == ControlAction::Throttle ||
           action == ControlAction::Brake || action == ControlAction::Clutch;
}

inline constexpr bool ActionIsSafetyCritical(ControlAction action) noexcept
{
    return action == ControlAction::Brake || action == ControlAction::Pause ||
           action == ControlAction::Recover || action == ControlAction::Restart ||
           action == ControlAction::MenuBack;
}

inline constexpr BindingLayer DefaultLayer(ControlAction action) noexcept
{
    switch (action)
    {
    case ControlAction::MenuUp:
    case ControlAction::MenuDown:
    case ControlAction::MenuLeft:
    case ControlAction::MenuRight:
    case ControlAction::MenuActivate:
    case ControlAction::MenuBack:
        return BindingLayer::Menu;
    case ControlAction::GarageActivate:
    case ControlAction::GarageNext:
    case ControlAction::GaragePrevious:
        return BindingLayer::Garage;
    case ControlAction::ReplayPlayPause:
    case ControlAction::ReplayNext:
    case ControlAction::ReplayPrevious:
    case ControlAction::ReplayHighlight:
        return BindingLayer::Replay;
    case ControlAction::Pause:
    case ControlAction::MenuToggle:
        return BindingLayer::Global;
    default:
        return BindingLayer::Driving;
    }
}

inline std::string_view ActionName(ControlAction action) noexcept
{
    switch (action)
    {
    case ControlAction::Steer: return "Steer";
    case ControlAction::Throttle: return "Throttle";
    case ControlAction::Brake: return "Brake";
    case ControlAction::Handbrake: return "Handbrake";
    case ControlAction::ShiftUp: return "ShiftUp";
    case ControlAction::ShiftDown: return "ShiftDown";
    case ControlAction::Clutch: return "Clutch";
    case ControlAction::Nitro: return "Nitro";
    case ControlAction::Recover: return "Recover";
    case ControlAction::Restart: return "Restart";
    case ControlAction::Pause: return "Pause";
    case ControlAction::MenuToggle: return "MenuToggle";
    case ControlAction::CameraNext: return "CameraNext";
    case ControlAction::CameraPrevious: return "CameraPrevious";
    case ControlAction::LookBack: return "LookBack";
    case ControlAction::Horn: return "Horn";
    case ControlAction::GarageActivate: return "GarageActivate";
    case ControlAction::GarageNext: return "GarageNext";
    case ControlAction::GaragePrevious: return "GaragePrevious";
    case ControlAction::MenuUp: return "MenuUp";
    case ControlAction::MenuDown: return "MenuDown";
    case ControlAction::MenuLeft: return "MenuLeft";
    case ControlAction::MenuRight: return "MenuRight";
    case ControlAction::MenuActivate: return "MenuActivate";
    case ControlAction::MenuBack: return "MenuBack";
    case ControlAction::TelemetryToggle: return "TelemetryToggle";
    case ControlAction::ReplayPlayPause: return "ReplayPlayPause";
    case ControlAction::ReplayNext: return "ReplayNext";
    case ControlAction::ReplayPrevious: return "ReplayPrevious";
    case ControlAction::ReplayHighlight: return "ReplayHighlight";
    case ControlAction::None:
    case ControlAction::Count:
        break;
    }
    return "None";
}

inline std::optional<ControlAction> ParseAction(std::string_view name) noexcept
{
    for (std::uint8_t value = 1; value < static_cast<std::uint8_t>(ControlAction::Count); ++value)
    {
        const auto action = static_cast<ControlAction>(value);
        if (ActionName(action) == name) return action;
    }
    return std::nullopt;
}

inline std::string_view DeviceKindName(DeviceKind kind) noexcept
{
    switch (kind)
    {
    case DeviceKind::KeyboardMouse: return "keyboard_mouse";
    case DeviceKind::Gamepad: return "gamepad";
    case DeviceKind::SteeringWheel: return "steering_wheel";
    case DeviceKind::Touch: return "touch";
    case DeviceKind::AccessibilityController: return "accessibility_controller";
    case DeviceKind::Unknown: break;
    }
    return "unknown";
}

inline std::string_view BindingKindName(BindingKind kind) noexcept
{
    switch (kind)
    {
    case BindingKind::Key: return "key";
    case BindingKind::MouseButton: return "mouse_button";
    case BindingKind::MouseAxis: return "mouse_axis";
    case BindingKind::GamepadButton: return "gamepad_button";
    case BindingKind::GamepadAxis: return "gamepad_axis";
    case BindingKind::WheelButton: return "wheel_button";
    case BindingKind::WheelAxis: return "wheel_axis";
    case BindingKind::TouchRegion: return "touch_region";
    case BindingKind::None: break;
    }
    return "none";
}

struct InputSample final
{
    DeviceId Device{};
    PhysicalControl Control{};
    InputEdge Edge = InputEdge::None;
    double Value = 0.0;
    double ClockSeconds = 0.0;
    std::uint64_t Sequence = 0;
    bool ApplicationFocused = true;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Device.Valid() && Control.Valid() && Edge != InputEdge::None &&
               Finite(Value) && Finite(ClockSeconds) && ClockSeconds >= 0.0 && Sequence > 0;
    }
};

struct ActionSignal final
{
    ControlAction Action = ControlAction::None;
    DeviceId Device{};
    InputEdge Edge = InputEdge::None;
    double Value = 0.0;
    double ClockSeconds = 0.0;
    ArbitrationReason Reason = ArbitrationReason::None;
    bool Consumed = false;
    bool Valid = false;
};

struct ControlRange final
{
    double Minimum = -1.0;
    double Center = 0.0;
    double Maximum = 1.0;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Finite(Minimum) && Finite(Center) && Finite(Maximum) &&
               Minimum < Center && Center < Maximum &&
               (Maximum - Minimum) > ControlEpsilon;
    }
};

struct AxisCalibration final
{
    ControlRange Raw{};
    double InnerDeadzone = 0.05;
    double OuterDeadzone = 0.02;
    double SaturationLow = 0.0;
    double SaturationHigh = 1.0;
    bool Inverted = false;
    bool Centered = true;
    bool Validated = false;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Raw.Valid() && Finite(InnerDeadzone) && InnerDeadzone >= 0.0 &&
               InnerDeadzone < 0.95 && Finite(OuterDeadzone) && OuterDeadzone >= 0.0 &&
               OuterDeadzone < 0.95 && InnerDeadzone + OuterDeadzone < 0.98 &&
               Finite(SaturationLow) && Finite(SaturationHigh) &&
               SaturationLow >= 0.0 && SaturationHigh <= 1.0 && SaturationLow < SaturationHigh;
    }
};

struct CurveParameters final
{
    CurveKind Kind = CurveKind::Linear;
    double Expo = 0.0;
    double Gain = 1.0;
    double CubicA = 0.0;
    double CubicB = 0.0;
    double CubicC = 1.0;
    double CubicD = 0.0;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Finite(Expo) && Expo >= -0.95 && Expo <= 4.0 &&
               Finite(Gain) && Gain > 0.0 && Gain <= 4.0 &&
               Finite(CubicA) && Finite(CubicB) && Finite(CubicC) && Finite(CubicD);
    }
};

struct AccessibilityOptions final
{
    double HudScale = 1.0;
    double UiScale = 1.0;
    double CameraShakeScale = 1.0;
    double CameraFovMotionScale = 1.0;
    double RumbleScale = 1.0;
    double SteeringAssist = 0.0;
    double ThrottleAssist = 0.0;
    double BrakeAssist = 0.0;
    double TouchTargetScale = 1.0;
    double TextContrastBoost = 0.0;
    bool HoldToToggle = false;
    bool StickyMenuNavigation = false;
    bool ReduceFlashing = false;
    bool HighContrastUi = false;
    bool LargeTelemetryText = false;
    bool OneHandedLayout = false;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Finite(HudScale) && HudScale >= 0.75 && HudScale <= 2.0 &&
               Finite(UiScale) && UiScale >= 0.75 && UiScale <= 2.0 &&
               Finite(CameraShakeScale) && CameraShakeScale >= 0.0 && CameraShakeScale <= 1.0 &&
               Finite(CameraFovMotionScale) && CameraFovMotionScale >= 0.0 && CameraFovMotionScale <= 1.0 &&
               Finite(RumbleScale) && RumbleScale >= 0.0 && RumbleScale <= 1.0 &&
               Finite(SteeringAssist) && SteeringAssist >= 0.0 && SteeringAssist <= 1.0 &&
               Finite(ThrottleAssist) && ThrottleAssist >= 0.0 && ThrottleAssist <= 1.0 &&
               Finite(BrakeAssist) && BrakeAssist >= 0.0 && BrakeAssist <= 1.0 &&
               Finite(TouchTargetScale) && TouchTargetScale >= 1.0 && TouchTargetScale <= 2.0 &&
               Finite(TextContrastBoost) && TextContrastBoost >= 0.0 && TextContrastBoost <= 1.0;
    }
};

struct ProfileIdentity final
{
    std::uint32_t Version = CurrentControlProfileVersion;
    std::uint64_t Revision = 1;
    std::string Name = "Default";

    [[nodiscard]] bool Valid() const noexcept
    {
        return Version > 0 && Version <= CurrentControlProfileVersion && Revision > 0 &&
               !Name.empty() && Name.size() <= MaximumProfileNameBytes;
    }
};

inline bool BindingLayersOverlap(BindingLayer a, BindingLayer b) noexcept
{
    if (a == BindingLayer::Global || b == BindingLayer::Global) return true;
    return a == b;
}

inline bool SamePhysicalControl(const ActionBinding& a, const ActionBinding& b) noexcept
{
    return a.Enabled && b.Enabled && a.Control == b.Control;
}

inline bool BindingConflict(const ActionBinding& a, const ActionBinding& b) noexcept
{
    if (!a.Valid() || !b.Valid() || !SamePhysicalControl(a, b)) return false;
    if (!BindingLayersOverlap(a.Layer, b.Layer)) return false;
    if (a.Action == b.Action) return false;
    return a.ConsumesInput || b.ConsumesInput;
}

inline bool ReservedSystemControl(const PhysicalControl& control) noexcept
{
    if (!control.Valid()) return true;
    // Portable policy only: these codes represent common OS-reserved escape/menu
    // combinations in the synthetic test matrix. Platform adapters can add stricter
    // rules but may never relax this baseline without an explicit migration.
    if (control.Kind == BindingKind::Key && (control.Code == 0 || control.Code == 0xffffu))
        return true;
    if (control.Kind == BindingKind::GamepadButton && control.Code >= 60u)
        return true;
    return false;
}

} // namespace latebrake::controls
