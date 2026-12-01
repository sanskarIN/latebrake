#pragma once

#include "Accessibility/ControlTypes.h"

#include <cstdint>
#include <string_view>

namespace latebrake::accessibility
{
enum class ActionValueKind : std::uint8_t
{
    Digital,
    SignedAxis,
    PositiveAxis,
};

struct ControlActionMetadata final
{
    ControlAction action = ControlAction::None;
    std::string_view label{};
    BindingContext preferredContext = BindingContext::Any;
    ActionValueKind valueKind = ActionValueKind::Digital;
    bool safetyCritical = false;
    bool repeatable = false;
};

inline constexpr ControlActionMetadata DescribeAction(
    ControlAction action) noexcept
{
    switch (action)
    {
        case ControlAction::Throttle:
            return {action, "Throttle", BindingContext::Driving,
                    ActionValueKind::PositiveAxis, false, false};
        case ControlAction::Brake:
            return {action, "Brake", BindingContext::Driving,
                    ActionValueKind::PositiveAxis, true, false};
        case ControlAction::Steer:
            return {action, "Steer", BindingContext::Driving,
                    ActionValueKind::SignedAxis, true, false};
        case ControlAction::Handbrake:
            return {action, "Handbrake", BindingContext::Driving,
                    ActionValueKind::Digital, true, false};
        case ControlAction::Nitro:
            return {action, "Nitro", BindingContext::Driving,
                    ActionValueKind::Digital, false, false};
        case ControlAction::ShiftUp:
            return {action, "Shift up", BindingContext::Driving,
                    ActionValueKind::Digital, false, true};
        case ControlAction::ShiftDown:
            return {action, "Shift down", BindingContext::Driving,
                    ActionValueKind::Digital, false, true};
        case ControlAction::LookBack:
            return {action, "Look back", BindingContext::Driving,
                    ActionValueKind::Digital, false, false};
        case ControlAction::CameraCycle:
            return {action, "Camera cycle", BindingContext::Driving,
                    ActionValueKind::Digital, false, true};
        case ControlAction::Pause:
            return {action, "Pause", BindingContext::Any,
                    ActionValueKind::Digital, true, false};
        case ControlAction::Restart:
            return {action, "Restart", BindingContext::Driving,
                    ActionValueKind::Digital, true, false};
        case ControlAction::Recover:
            return {action, "Recover", BindingContext::Driving,
                    ActionValueKind::Digital, true, false};
        case ControlAction::GhostToggle:
            return {action, "Ghost toggle", BindingContext::Driving,
                    ActionValueKind::Digital, false, true};
        case ControlAction::MenuAccept:
            return {action, "Accept", BindingContext::Menu,
                    ActionValueKind::Digital, true, true};
        case ControlAction::MenuBack:
            return {action, "Back", BindingContext::Menu,
                    ActionValueKind::Digital, true, true};
        case ControlAction::MenuNext:
            return {action, "Next", BindingContext::Menu,
                    ActionValueKind::Digital, false, true};
        case ControlAction::MenuPrevious:
            return {action, "Previous", BindingContext::Menu,
                    ActionValueKind::Digital, false, true};
        default:
            return {};
    }
}

inline constexpr bool SignalKindCompatible(
    const ControlActionMetadata& metadata,
    InputSignalKind signalKind) noexcept
{
    if (metadata.action == ControlAction::None)
    {
        return false;
    }
    if (metadata.valueKind == ActionValueKind::SignedAxis ||
        metadata.valueKind == ActionValueKind::PositiveAxis)
    {
        return signalKind == InputSignalKind::Axis ||
               signalKind == InputSignalKind::Button ||
               signalKind == InputSignalKind::TouchRegion;
    }
    return signalKind == InputSignalKind::Button ||
           signalKind == InputSignalKind::Hat ||
           signalKind == InputSignalKind::TouchRegion;
}
} // namespace latebrake::accessibility
