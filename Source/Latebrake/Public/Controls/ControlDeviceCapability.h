#pragma once

#include "Controls/ControlTypes.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
struct DeviceCapabilities final
{
    DeviceId Id{};
    std::uint16_t ButtonCount = 0;
    std::uint16_t AxisCount = 0;
    bool HasSeparateTriggers = false;
    bool HasRumble = false;
    bool HasHaptics = false;
    bool HasGyro = false;
    bool HasTouchSurface = false;
    bool HasClutch = false;
    bool HasForceFeedback = false;
    bool SupportsMenuNavigation = false;
    bool Valid = false;
};

inline DeviceCapabilities BaselineCapabilities(DeviceId id) noexcept
{
    DeviceCapabilities c;
    c.Id = id;
    if (!id.Valid()) return c;
    switch (id.Kind)
    {
    case DeviceKind::KeyboardMouse:
        c.ButtonCount = MaximumButtonsPerDevice;
        c.AxisCount = 2;
        c.SupportsMenuNavigation = true;
        break;
    case DeviceKind::Gamepad:
        c.ButtonCount = 16;
        c.AxisCount = 6;
        c.HasSeparateTriggers = true;
        c.HasRumble = true;
        c.SupportsMenuNavigation = true;
        break;
    case DeviceKind::SteeringWheel:
        c.ButtonCount = 24;
        c.AxisCount = 6;
        c.HasSeparateTriggers = true;
        c.HasClutch = true;
        c.HasForceFeedback = true;
        c.SupportsMenuNavigation = true;
        break;
    case DeviceKind::Touch:
        c.ButtonCount = 12;
        c.AxisCount = 2;
        c.HasTouchSurface = true;
        c.SupportsMenuNavigation = true;
        break;
    case DeviceKind::AccessibilityController:
        c.ButtonCount = 32;
        c.AxisCount = 8;
        c.HasSeparateTriggers = true;
        c.SupportsMenuNavigation = true;
        break;
    case DeviceKind::Unknown:
        return c;
    }
    c.Valid = true;
    return c;
}

struct CapabilityRequirement final
{
    bool NeedsAnalogSteering = false;
    bool NeedsSeparatePedals = false;
    bool NeedsRumble = false;
    bool NeedsMenuNavigation = true;
    std::uint16_t MinimumButtons = 6;
    std::uint16_t MinimumAxes = 0;
};

struct CapabilityReview final
{
    std::size_t Missing = 0;
    bool AnalogSteeringAvailable = false;
    bool SeparatePedalsAvailable = false;
    bool RumbleAvailable = false;
    bool MenuNavigationAvailable = false;
    bool EnoughButtons = false;
    bool EnoughAxes = false;
    bool Valid = false;
};

inline CapabilityReview ReviewCapabilities(const DeviceCapabilities& device,
                                           CapabilityRequirement requirement = {}) noexcept
{
    CapabilityReview review;
    if (!device.Valid) return review;
    review.AnalogSteeringAvailable = device.AxisCount >= 1;
    review.SeparatePedalsAvailable = device.HasSeparateTriggers || device.AxisCount >= 3;
    review.RumbleAvailable = device.HasRumble || device.HasHaptics || device.HasForceFeedback;
    review.MenuNavigationAvailable = device.SupportsMenuNavigation;
    review.EnoughButtons = device.ButtonCount >= requirement.MinimumButtons;
    review.EnoughAxes = device.AxisCount >= requirement.MinimumAxes;
    if (requirement.NeedsAnalogSteering && !review.AnalogSteeringAvailable) ++review.Missing;
    if (requirement.NeedsSeparatePedals && !review.SeparatePedalsAvailable) ++review.Missing;
    if (requirement.NeedsRumble && !review.RumbleAvailable) ++review.Missing;
    if (requirement.NeedsMenuNavigation && !review.MenuNavigationAvailable) ++review.Missing;
    if (!review.EnoughButtons) ++review.Missing;
    if (!review.EnoughAxes) ++review.Missing;
    review.Valid = true;
    return review;
}

} // namespace latebrake::controls
