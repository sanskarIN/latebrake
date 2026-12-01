#pragma once

#include "Accessibility/ControlProfile.h"
#include "Accessibility/ProfileValidation.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace latebrake::accessibility
{
enum class AccessibilityMenuSection : std::uint8_t
{
    Controls,
    Calibration,
    Readability,
    Motion,
    Haptics,
    Assistance,
    Diagnostics,
};

enum class AccessibilityMenuRowKind : std::uint8_t
{
    Header,
    Action,
    Toggle,
    Scalar,
    Choice,
    Command,
    Diagnostic,
};

struct AccessibilityMenuRow final
{
    AccessibilityMenuSection section = AccessibilityMenuSection::Controls;
    AccessibilityMenuRowKind kind = AccessibilityMenuRowKind::Header;
    std::string_view label{};
    ControlAction action = ControlAction::None;
    bool enabled = true;
    bool warning = false;
};

struct AccessibilityMenuModel final
{
    static constexpr std::size_t Capacity = 96;
    std::array<AccessibilityMenuRow, Capacity> rows{};
    std::size_t count = 0;
    std::size_t selected = 0;

    bool Add(AccessibilityMenuRow row) noexcept
    {
        if (count >= rows.size() || row.label.empty())
        {
            return false;
        }
        rows[count++] = row;
        return true;
    }

    const AccessibilityMenuRow* Selected() const noexcept
    {
        return selected < count ? &rows[selected] : nullptr;
    }

    bool Select(std::size_t index) noexcept
    {
        if (index >= count)
        {
            return false;
        }
        selected = index;
        return true;
    }

    bool Move(int direction) noexcept
    {
        if (count == 0 || direction == 0)
        {
            return false;
        }
        const int step = direction > 0 ? 1 : -1;
        std::size_t cursor = selected;
        for (std::size_t attempts = 0; attempts < count; ++attempts)
        {
            if (step > 0)
            {
                cursor = (cursor + 1) % count;
            }
            else
            {
                cursor = cursor == 0 ? count - 1 : cursor - 1;
            }
            if (rows[cursor].enabled &&
                rows[cursor].kind != AccessibilityMenuRowKind::Header)
            {
                selected = cursor;
                return true;
            }
        }
        return false;
    }
};

inline AccessibilityMenuModel BuildAccessibilityMenu(
    const ControlProfile& profile) noexcept
{
    AccessibilityMenuModel model;
    const auto validation = ValidateControlProfile(profile);

    model.Add({
        AccessibilityMenuSection::Controls,
        AccessibilityMenuRowKind::Header,
        "CONTROLS",
    });
    constexpr std::array<ControlAction, 17> actions{
        ControlAction::Throttle,
        ControlAction::Brake,
        ControlAction::Steer,
        ControlAction::Handbrake,
        ControlAction::Nitro,
        ControlAction::ShiftUp,
        ControlAction::ShiftDown,
        ControlAction::LookBack,
        ControlAction::CameraCycle,
        ControlAction::Pause,
        ControlAction::Restart,
        ControlAction::Recover,
        ControlAction::GhostToggle,
        ControlAction::MenuAccept,
        ControlAction::MenuBack,
        ControlAction::MenuNext,
        ControlAction::MenuPrevious,
    };
    for (const auto action : actions)
    {
        model.Add({
            AccessibilityMenuSection::Controls,
            AccessibilityMenuRowKind::Action,
            ActionName(action),
            action,
            true,
            profile.bindings.CountAction(action) == 0,
        });
    }

    model.Add({
        AccessibilityMenuSection::Calibration,
        AccessibilityMenuRowKind::Header,
        "CALIBRATION",
    });
    model.Add({
        AccessibilityMenuSection::Calibration,
        AccessibilityMenuRowKind::Command,
        "Calibrate steering",
        ControlAction::Steer,
        true,
        validation.Contains(ProfileValidationCode::InvalidCalibration),
    });
    model.Add({
        AccessibilityMenuSection::Calibration,
        AccessibilityMenuRowKind::Command,
        "Calibrate throttle",
        ControlAction::Throttle,
    });
    model.Add({
        AccessibilityMenuSection::Calibration,
        AccessibilityMenuRowKind::Command,
        "Calibrate brake",
        ControlAction::Brake,
    });

    model.Add({
        AccessibilityMenuSection::Readability,
        AccessibilityMenuRowKind::Header,
        "READABILITY",
    });
    model.Add({
        AccessibilityMenuSection::Readability,
        AccessibilityMenuRowKind::Choice,
        "Text size",
    });
    model.Add({
        AccessibilityMenuSection::Readability,
        AccessibilityMenuRowKind::Scalar,
        "HUD opacity",
    });
    model.Add({
        AccessibilityMenuSection::Readability,
        AccessibilityMenuRowKind::Scalar,
        "Contrast",
    });
    model.Add({
        AccessibilityMenuSection::Readability,
        AccessibilityMenuRowKind::Toggle,
        "High-contrast markers",
    });
    model.Add({
        AccessibilityMenuSection::Readability,
        AccessibilityMenuRowKind::Toggle,
        "Reduce flashing",
    });
    model.Add({
        AccessibilityMenuSection::Readability,
        AccessibilityMenuRowKind::Toggle,
        "Color-independent signals",
    });

    model.Add({
        AccessibilityMenuSection::Motion,
        AccessibilityMenuRowKind::Header,
        "MOTION COMFORT",
    });
    model.Add({
        AccessibilityMenuSection::Motion,
        AccessibilityMenuRowKind::Choice,
        "Motion preset",
    });
    model.Add({
        AccessibilityMenuSection::Motion,
        AccessibilityMenuRowKind::Scalar,
        "Camera shake",
    });
    model.Add({
        AccessibilityMenuSection::Motion,
        AccessibilityMenuRowKind::Scalar,
        "Speed FOV",
    });
    model.Add({
        AccessibilityMenuSection::Motion,
        AccessibilityMenuRowKind::Toggle,
        "Horizon lock",
    });

    model.Add({
        AccessibilityMenuSection::Haptics,
        AccessibilityMenuRowKind::Header,
        "HAPTICS",
    });
    model.Add({
        AccessibilityMenuSection::Haptics,
        AccessibilityMenuRowKind::Toggle,
        "Haptics enabled",
    });
    model.Add({
        AccessibilityMenuSection::Haptics,
        AccessibilityMenuRowKind::Scalar,
        "Master haptic strength",
    });
    model.Add({
        AccessibilityMenuSection::Haptics,
        AccessibilityMenuRowKind::Scalar,
        "Impact haptic strength",
    });

    model.Add({
        AccessibilityMenuSection::Assistance,
        AccessibilityMenuRowKind::Header,
        "DRIVING ASSISTANCE",
    });
    model.Add({
        AccessibilityMenuSection::Assistance,
        AccessibilityMenuRowKind::Choice,
        "Steering assistance",
    });
    model.Add({
        AccessibilityMenuSection::Assistance,
        AccessibilityMenuRowKind::Choice,
        "Throttle assistance",
    });
    model.Add({
        AccessibilityMenuSection::Assistance,
        AccessibilityMenuRowKind::Choice,
        "Brake assistance",
    });

    model.Add({
        AccessibilityMenuSection::Diagnostics,
        AccessibilityMenuRowKind::Header,
        "DIAGNOSTICS",
    });
    model.Add({
        AccessibilityMenuSection::Diagnostics,
        AccessibilityMenuRowKind::Diagnostic,
        "Profile health",
        ControlAction::None,
        true,
        !validation.Ok(),
    });
    model.Add({
        AccessibilityMenuSection::Diagnostics,
        AccessibilityMenuRowKind::Command,
        "Reset to default",
    });

    for (std::size_t i = 0; i < model.count; ++i)
    {
        if (model.rows[i].kind != AccessibilityMenuRowKind::Header &&
            model.rows[i].enabled)
        {
            model.selected = i;
            break;
        }
    }
    return model;
}
} // namespace latebrake::accessibility
