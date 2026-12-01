#pragma once

#include "Controls/ControlTypes.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
enum class ControlContext : std::uint8_t
{
    Driving,
    PauseMenu,
    Garage,
    Replay,
    Results,
    Loading,
    Unfocused
};

struct ContextPolicy final
{
    ControlContext Context = ControlContext::Driving;
    bool RaceGreen = false;
    bool MenuOpen = false;
    bool Focused = true;
    bool AllowDrivingLayer = true;
    bool AllowMenuLayer = false;
    bool AllowGarageLayer = false;
    bool AllowReplayLayer = false;
    bool AllowGlobalLayer = true;
    bool ConsumeInactiveLayers = false;
    bool Valid = false;
};

inline ContextPolicy BuildContextPolicy(ControlContext context,
                                        bool raceGreen,
                                        bool focused) noexcept
{
    ContextPolicy policy;
    policy.Context = context;
    policy.RaceGreen = raceGreen;
    policy.Focused = focused;
    policy.AllowGlobalLayer = focused;
    if (!focused || context == ControlContext::Unfocused)
    {
        policy.Context = ControlContext::Unfocused;
        policy.AllowDrivingLayer = false;
        policy.AllowMenuLayer = false;
        policy.AllowGarageLayer = false;
        policy.AllowReplayLayer = false;
        policy.AllowGlobalLayer = false;
        policy.Valid = true;
        return policy;
    }
    switch (context)
    {
    case ControlContext::Driving:
        policy.AllowDrivingLayer = raceGreen;
        policy.Valid = true;
        break;
    case ControlContext::PauseMenu:
        policy.MenuOpen = true;
        policy.AllowDrivingLayer = false;
        policy.AllowMenuLayer = true;
        policy.Valid = true;
        break;
    case ControlContext::Garage:
        policy.MenuOpen = true;
        policy.AllowDrivingLayer = false;
        policy.AllowMenuLayer = true;
        policy.AllowGarageLayer = true;
        policy.Valid = true;
        break;
    case ControlContext::Replay:
    case ControlContext::Results:
        policy.MenuOpen = context == ControlContext::Results;
        policy.AllowDrivingLayer = false;
        policy.AllowMenuLayer = true;
        policy.AllowReplayLayer = true;
        policy.Valid = true;
        break;
    case ControlContext::Loading:
        policy.AllowDrivingLayer = false;
        policy.AllowMenuLayer = false;
        policy.AllowGlobalLayer = true;
        policy.Valid = true;
        break;
    case ControlContext::Unfocused:
        break;
    }
    return policy;
}

inline bool LayerAllowed(BindingLayer layer, const ContextPolicy& policy) noexcept
{
    if (!policy.Valid) return false;
    switch (layer)
    {
    case BindingLayer::Driving: return policy.AllowDrivingLayer;
    case BindingLayer::Menu: return policy.AllowMenuLayer;
    case BindingLayer::Garage: return policy.AllowGarageLayer;
    case BindingLayer::Replay: return policy.AllowReplayLayer;
    case BindingLayer::Global: return policy.AllowGlobalLayer;
    }
    return false;
}

inline bool ActionAllowed(ControlAction action, const ContextPolicy& policy) noexcept
{
    if (action == ControlAction::None || action >= ControlAction::Count || !policy.Valid) return false;
    return LayerAllowed(DefaultLayer(action), policy);
}

struct ContextTransition final
{
    ControlContext From = ControlContext::Driving;
    ControlContext To = ControlContext::Driving;
    bool ClearDrivingInputs = false;
    bool ClearMenuRepeats = false;
    bool ReleaseTouchOwners = false;
    bool RequireNeutralBeforeResume = false;
    bool Valid = false;
};

inline ContextTransition ReviewContextTransition(ControlContext from,
                                                 ControlContext to,
                                                 bool focused) noexcept
{
    ContextTransition transition;
    transition.From = from;
    transition.To = focused ? to : ControlContext::Unfocused;
    transition.ClearDrivingInputs = transition.To != ControlContext::Driving ||
                                    from == ControlContext::Unfocused;
    transition.ClearMenuRepeats = from != transition.To;
    transition.ReleaseTouchOwners = transition.To == ControlContext::Unfocused ||
                                     transition.To == ControlContext::Loading;
    transition.RequireNeutralBeforeResume = transition.To == ControlContext::Driving &&
                                            from != ControlContext::Driving;
    transition.Valid = true;
    return transition;
}

} // namespace latebrake::controls
