#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace latebrake::accessibility
{
constexpr std::size_t MaximumBindings = 64;
constexpr std::size_t MaximumDevices = 8;
constexpr std::size_t MaximumProfileNameBytes = 48;
constexpr std::size_t MaximumAuditEvents = 256;
constexpr std::size_t MaximumDiagnosticEntries = 128;

enum class InputDeviceKind : std::uint8_t
{
    Unknown,
    KeyboardMouse,
    Gamepad,
    Touch,
    Wheel,
};

enum class InputSignalKind : std::uint8_t
{
    Button,
    Axis,
    Hat,
    TouchRegion,
};

enum class ControlAction : std::uint16_t
{
    None,
    Throttle,
    Brake,
    Steer,
    Handbrake,
    Nitro,
    ShiftUp,
    ShiftDown,
    LookBack,
    CameraCycle,
    Pause,
    Restart,
    Recover,
    GhostToggle,
    MenuAccept,
    MenuBack,
    MenuNext,
    MenuPrevious,
    Count,
};

enum class BindingContext : std::uint8_t
{
    Any,
    Driving,
    Menu,
};

enum class BindingConflictKind : std::uint8_t
{
    None,
    ExactDuplicate,
    SameSignalSameContext,
    AxisButtonCollision,
    ReservedSignal,
    InvalidSignal,
};

enum class DeviceTransitionReason : std::uint8_t
{
    None,
    FirstInput,
    MoreRecentInput,
    DeviceDisconnected,
    FocusLoss,
    ExplicitPreference,
};

enum class ProfileValidationCode : std::uint16_t
{
    None,
    InvalidVersion,
    EmptyName,
    NameTooLong,
    DuplicateBinding,
    MissingThrottle,
    MissingBrake,
    MissingSteer,
    MissingMenuAccept,
    InvalidCalibration,
    InvalidDeadzone,
    InvalidSensitivity,
    InvalidHaptics,
    InvalidMotionComfort,
    InvalidReadability,
    InvalidAssist,
    ReservedBinding,
    TooManyBindings,
};

enum class DiagnosticSeverity : std::uint8_t
{
    Info,
    Warning,
    Error,
};

enum class AssistMode : std::uint8_t
{
    Off,
    Gentle,
    Moderate,
};

enum class TextScalePreset : std::uint8_t
{
    Compact,
    Default,
    Large,
    ExtraLarge,
};

enum class MotionComfortPreset : std::uint8_t
{
    Full,
    Reduced,
    Minimal,
};

struct SignalId final
{
    InputDeviceKind device = InputDeviceKind::Unknown;
    InputSignalKind kind = InputSignalKind::Button;
    std::uint16_t code = 0;
    std::uint16_t subcode = 0;

    constexpr bool operator==(const SignalId&) const noexcept = default;

    constexpr bool Valid() const noexcept
    {
        return device != InputDeviceKind::Unknown &&
               code != 0 &&
               static_cast<unsigned>(kind) <= static_cast<unsigned>(InputSignalKind::TouchRegion);
    }
};

struct ControlBinding final
{
    ControlAction action = ControlAction::None;
    BindingContext context = BindingContext::Any;
    SignalId signal{};
    bool inverted = false;
    double scale = 1.0;

    bool Valid() const noexcept
    {
        return action != ControlAction::None &&
               action != ControlAction::Count &&
               signal.Valid() &&
               std::isfinite(scale) &&
               scale > 0.0 &&
               scale <= 4.0;
    }
};

struct AxisCalibration final
{
    double physicalMinimum = -1.0;
    double physicalCenter = 0.0;
    double physicalMaximum = 1.0;
    double innerDeadzone = 0.05;
    double outerDeadzone = 0.02;
    double sensitivity = 1.0;
    double exponent = 1.0;
    bool inverted = false;

    bool Valid() const noexcept
    {
        return std::isfinite(physicalMinimum) &&
               std::isfinite(physicalCenter) &&
               std::isfinite(physicalMaximum) &&
               std::isfinite(innerDeadzone) &&
               std::isfinite(outerDeadzone) &&
               std::isfinite(sensitivity) &&
               std::isfinite(exponent) &&
               physicalMinimum < physicalCenter &&
               physicalCenter < physicalMaximum &&
               innerDeadzone >= 0.0 && innerDeadzone < 0.95 &&
               outerDeadzone >= 0.0 && outerDeadzone < 0.95 &&
               innerDeadzone + outerDeadzone < 0.98 &&
               sensitivity > 0.0 && sensitivity <= 4.0 &&
               exponent >= 0.25 && exponent <= 4.0;
    }
};

struct HapticPreferences final
{
    double masterStrength = 1.0;
    double engineStrength = 0.7;
    double impactStrength = 1.0;
    double roadStrength = 0.6;
    bool enabled = true;

    bool Valid() const noexcept
    {
        auto valid = [](double value) noexcept {
            return std::isfinite(value) && value >= 0.0 && value <= 1.0;
        };
        return valid(masterStrength) && valid(engineStrength) &&
               valid(impactStrength) && valid(roadStrength);
    }
};

struct ReadabilityPreferences final
{
    TextScalePreset textScale = TextScalePreset::Default;
    double hudOpacity = 1.0;
    double contrast = 1.0;
    bool highContrastMarkers = false;
    bool reduceFlashing = false;
    bool colorIndependentSignals = false;

    bool Valid() const noexcept
    {
        return std::isfinite(hudOpacity) && hudOpacity >= 0.35 && hudOpacity <= 1.0 &&
               std::isfinite(contrast) && contrast >= 0.75 && contrast <= 1.5;
    }
};

struct MotionComfortPreferences final
{
    MotionComfortPreset preset = MotionComfortPreset::Full;
    double cameraShakeScale = 1.0;
    double speedFovScale = 1.0;
    double lookAheadScale = 1.0;
    bool horizonLock = false;

    bool Valid() const noexcept
    {
        auto valid = [](double value) noexcept {
            return std::isfinite(value) && value >= 0.0 && value <= 1.0;
        };
        return valid(cameraShakeScale) && valid(speedFovScale) && valid(lookAheadScale);
    }
};

struct AssistPreferences final
{
    AssistMode steering = AssistMode::Off;
    AssistMode throttle = AssistMode::Off;
    AssistMode braking = AssistMode::Off;
    double steeringStrength = 0.0;
    double throttleSmoothing = 0.0;
    double brakeSupport = 0.0;

    bool Valid() const noexcept
    {
        auto valid = [](double value) noexcept {
            return std::isfinite(value) && value >= 0.0 && value <= 1.0;
        };
        return valid(steeringStrength) && valid(throttleSmoothing) && valid(brakeSupport) &&
               (steering != AssistMode::Off || steeringStrength == 0.0) &&
               (throttle != AssistMode::Off || throttleSmoothing == 0.0) &&
               (braking != AssistMode::Off || brakeSupport == 0.0);
    }
};

inline constexpr bool IsDrivingAction(ControlAction action) noexcept
{
    switch (action)
    {
        case ControlAction::Throttle:
        case ControlAction::Brake:
        case ControlAction::Steer:
        case ControlAction::Handbrake:
        case ControlAction::Nitro:
        case ControlAction::ShiftUp:
        case ControlAction::ShiftDown:
        case ControlAction::LookBack:
        case ControlAction::CameraCycle:
        case ControlAction::Pause:
        case ControlAction::Restart:
        case ControlAction::Recover:
        case ControlAction::GhostToggle:
            return true;
        default:
            return false;
    }
}

inline constexpr bool IsMenuAction(ControlAction action) noexcept
{
    switch (action)
    {
        case ControlAction::MenuAccept:
        case ControlAction::MenuBack:
        case ControlAction::MenuNext:
        case ControlAction::MenuPrevious:
        case ControlAction::Pause:
            return true;
        default:
            return false;
    }
}

inline constexpr bool ContextsOverlap(BindingContext left, BindingContext right) noexcept
{
    return left == BindingContext::Any ||
           right == BindingContext::Any ||
           left == right;
}

inline constexpr std::string_view ActionName(ControlAction action) noexcept
{
    switch (action)
    {
        case ControlAction::Throttle: return "Throttle";
        case ControlAction::Brake: return "Brake";
        case ControlAction::Steer: return "Steer";
        case ControlAction::Handbrake: return "Handbrake";
        case ControlAction::Nitro: return "Nitro";
        case ControlAction::ShiftUp: return "ShiftUp";
        case ControlAction::ShiftDown: return "ShiftDown";
        case ControlAction::LookBack: return "LookBack";
        case ControlAction::CameraCycle: return "CameraCycle";
        case ControlAction::Pause: return "Pause";
        case ControlAction::Restart: return "Restart";
        case ControlAction::Recover: return "Recover";
        case ControlAction::GhostToggle: return "GhostToggle";
        case ControlAction::MenuAccept: return "MenuAccept";
        case ControlAction::MenuBack: return "MenuBack";
        case ControlAction::MenuNext: return "MenuNext";
        case ControlAction::MenuPrevious: return "MenuPrevious";
        default: return "None";
    }
}

inline constexpr std::string_view DeviceName(InputDeviceKind device) noexcept
{
    switch (device)
    {
        case InputDeviceKind::KeyboardMouse: return "KeyboardMouse";
        case InputDeviceKind::Gamepad: return "Gamepad";
        case InputDeviceKind::Touch: return "Touch";
        case InputDeviceKind::Wheel: return "Wheel";
        default: return "Unknown";
    }
}
} // namespace latebrake::accessibility
