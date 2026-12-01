#pragma once

#include "Accessibility/BindingMap.h"
#include "Accessibility/ControlActionMetadata.h"
#include "Accessibility/DeviceTracker.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace latebrake::accessibility
{
struct PromptGlyph final
{
    InputDeviceKind device = InputDeviceKind::Unknown;
    InputSignalKind signalKind = InputSignalKind::Button;
    std::uint16_t signalCode = 0;
    std::string_view fallbackText{};
    bool valid = false;
};

inline std::string_view KeyboardKeyName(std::uint16_t code) noexcept
{
    switch (code)
    {
        case 13: return "Enter";
        case 27: return "Escape";
        case 32: return "Space";
        case 37: return "Left";
        case 38: return "Up";
        case 39: return "Right";
        case 40: return "Down";
        case 65: return "A";
        case 68: return "D";
        case 83: return "S";
        case 87: return "W";
        default: return "Key";
    }
}

inline std::string_view GamepadSignalName(
    InputSignalKind kind,
    std::uint16_t code) noexcept
{
    if (kind == InputSignalKind::Axis)
    {
        switch (code)
        {
            case 0: return "Left stick X";
            case 1: return "Left stick Y";
            case 2: return "Right stick X";
            case 3: return "Right stick Y";
            case 4: return "Left trigger";
            case 5: return "Right trigger";
            default: return "Gamepad axis";
        }
    }
    switch (code)
    {
        case 0: return "South button";
        case 1: return "East button";
        case 2: return "West button";
        case 3: return "North button";
        case 4: return "Left shoulder";
        case 5: return "Right shoulder";
        case 6: return "Back";
        case 7: return "Start";
        default: return "Gamepad button";
    }
}

inline PromptGlyph DescribePromptGlyph(
    const ControlBinding& binding) noexcept
{
    PromptGlyph result;
    if (!binding.Valid())
    {
        return result;
    }
    result.device = binding.signal.device;
    result.signalKind = binding.signal.kind;
    result.signalCode = binding.signal.code;
    switch (binding.signal.device)
    {
        case InputDeviceKind::KeyboardMouse:
            result.fallbackText = KeyboardKeyName(binding.signal.code);
            break;
        case InputDeviceKind::Gamepad:
        case InputDeviceKind::Wheel:
            result.fallbackText =
                GamepadSignalName(binding.signal.kind, binding.signal.code);
            break;
        case InputDeviceKind::Touch:
            result.fallbackText = "Touch control";
            break;
        default:
            result.fallbackText = "Control";
            break;
    }
    result.valid = true;
    return result;
}

struct ActionPrompt final
{
    ControlAction action = ControlAction::None;
    std::string_view actionLabel{};
    PromptGlyph primary{};
    PromptGlyph alternate{};
    int bindingsFound = 0;
    bool valid = false;
};

inline ActionPrompt BuildActionPrompt(
    const BindingMap& bindings,
    ControlAction action,
    BindingContext context,
    InputDeviceKind preferredDevice) noexcept
{
    ActionPrompt result;
    const auto metadata = DescribeAction(action);
    if (metadata.action == ControlAction::None)
    {
        return result;
    }
    result.action = action;
    result.actionLabel = metadata.label;

    std::array<const ControlBinding*, MaximumBindings> matches{};
    std::size_t count = 0;
    for (std::size_t i = 0; i < bindings.Size(); ++i)
    {
        const auto* entry = bindings.At(i);
        if (!entry || !entry->Valid() || entry->action != action)
        {
            continue;
        }
        if (entry->context != BindingContext::Any &&
            entry->context != context)
        {
            continue;
        }
        matches[count++] = entry;
    }
    if (count == 0)
    {
        return result;
    }
    const ControlBinding* primary = nullptr;
    for (std::size_t i = 0; i < count; ++i)
    {
        if (matches[i]->signal.device == preferredDevice)
        {
            primary = matches[i];
            break;
        }
    }
    if (!primary)
    {
        primary = matches[0];
    }
    result.primary = DescribePromptGlyph(*primary);
    for (std::size_t i = 0; i < count; ++i)
    {
        if (matches[i] != primary)
        {
            result.alternate = DescribePromptGlyph(*matches[i]);
            break;
        }
    }
    result.bindingsFound = static_cast<int>(count);
    result.valid = result.primary.valid;
    return result;
}
} // namespace latebrake::accessibility
