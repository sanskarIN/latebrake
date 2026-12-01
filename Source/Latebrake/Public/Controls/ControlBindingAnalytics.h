#pragma once

#include "Controls/ControlBindingProfile.h"
#include "Controls/ControlConflictResolver.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
struct ActionCoverage final
{
    ControlAction Action = ControlAction::None;
    std::size_t EnabledBindings = 0;
    std::size_t PrimaryBindings = 0;
    std::size_t DeviceKinds = 0;
    bool HasDigital = false;
    bool HasAnalog = false;
    bool SafetyCritical = false;
    bool Valid = false;
};

struct BindingAnalytics final
{
    std::array<ActionCoverage, static_cast<std::size_t>(ControlAction::Count)> Actions{};
    std::array<std::size_t, 6> DeviceBindingCounts{};
    std::size_t TotalBindings = 0;
    std::size_t EnabledBindings = 0;
    std::size_t AnalogBindings = 0;
    std::size_t DigitalBindings = 0;
    std::size_t ActionsCovered = 0;
    std::size_t RequiredActionsCovered = 0;
    std::size_t BlockingConflicts = 0;
    std::size_t RecoverableConflicts = 0;
    double CoverageRatio = 0.0;
    double RequiredCoverageRatio = 0.0;
    bool Valid = false;
};

inline BindingAnalytics AnalyzeBindings(const ControlBindingProfile& profile) noexcept
{
    BindingAnalytics analytics;
    const auto audit = profile.Audit();
    if (!audit.Valid) return analytics;
    analytics.TotalBindings = profile.Size();
    std::array<std::array<bool, 6>, static_cast<std::size_t>(ControlAction::Count)> devices{};
    for (std::size_t i = 0; i < profile.Size(); ++i)
    {
        const auto* binding = profile.At(i);
        if (!binding || !binding->Valid()) return {};
        if (!binding->Enabled) continue;
        ++analytics.EnabledBindings;
        if (binding->Control.IsAxis()) ++analytics.AnalogBindings;
        else ++analytics.DigitalBindings;
        const auto deviceIndex = static_cast<std::size_t>(binding->Control.Device);
        if (deviceIndex < analytics.DeviceBindingCounts.size())
            ++analytics.DeviceBindingCounts[deviceIndex];
        const auto actionIndex = static_cast<std::size_t>(binding->Action);
        auto& coverage = analytics.Actions[actionIndex];
        coverage.Action = binding->Action;
        ++coverage.EnabledBindings;
        if (binding->Primary) ++coverage.PrimaryBindings;
        coverage.HasAnalog |= binding->Control.IsAxis();
        coverage.HasDigital |= !binding->Control.IsAxis();
        coverage.SafetyCritical = ActionIsSafetyCritical(binding->Action);
        if (deviceIndex < devices[actionIndex].size()) devices[actionIndex][deviceIndex] = true;
    }
    std::size_t requiredTotal = 0;
    for (std::uint8_t raw = 1; raw < static_cast<std::uint8_t>(ControlAction::Count); ++raw)
    {
        const auto action = static_cast<ControlAction>(raw);
        const auto index = static_cast<std::size_t>(action);
        auto& coverage = analytics.Actions[index];
        if (coverage.EnabledBindings > 0)
        {
            ++analytics.ActionsCovered;
            coverage.Valid = true;
            for (bool present : devices[index]) coverage.DeviceKinds += present ? 1u : 0u;
        }
        if (RequiredAction(action))
        {
            ++requiredTotal;
            if (coverage.EnabledBindings > 0) ++analytics.RequiredActionsCovered;
        }
    }
    const std::size_t possibleActions = static_cast<std::size_t>(ControlAction::Count) - 1;
    analytics.CoverageRatio = possibleActions > 0 ?
        static_cast<double>(analytics.ActionsCovered) / static_cast<double>(possibleActions) : 0.0;
    analytics.RequiredCoverageRatio = requiredTotal > 0 ?
        static_cast<double>(analytics.RequiredActionsCovered) / static_cast<double>(requiredTotal) : 0.0;
    const auto conflicts = AnalyzeConflicts(profile);
    if (!conflicts.Valid) return {};
    analytics.BlockingConflicts = conflicts.Blocking;
    analytics.RecoverableConflicts = conflicts.Recoverable;
    analytics.Valid = true;
    return analytics;
}

inline bool HasCrossDeviceFallback(const BindingAnalytics& analytics,
                                   ControlAction action) noexcept
{
    if (!analytics.Valid || action <= ControlAction::None || action >= ControlAction::Count) return false;
    return analytics.Actions[static_cast<std::size_t>(action)].DeviceKinds >= 2;
}

} // namespace latebrake::controls
