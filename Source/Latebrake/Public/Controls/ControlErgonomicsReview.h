#pragma once

#include "Controls/ControlBindingAnalytics.h"
#include "Controls/ControlProfileDiff.h"
#include <algorithm>
#include <cmath>

namespace latebrake::controls
{
struct ErgonomicsPolicy final
{
    std::size_t MaximumPrimaryBindingsPerDevice = 24;
    std::size_t MinimumSafetyFallbackDevices = 1;
    double MaximumSimultaneousHoldBurden = 3.0;
    bool RequirePauseReachability = true;
    bool RequireMenuBackReachability = true;
    bool PreferSeparateBrakeAndThrottle = true;

    [[nodiscard]] bool Valid() const noexcept
    {
        return MaximumPrimaryBindingsPerDevice >= 6 && MaximumPrimaryBindingsPerDevice <= MaximumBindings &&
               MinimumSafetyFallbackDevices >= 1 && MinimumSafetyFallbackDevices <= 5 &&
               Finite(MaximumSimultaneousHoldBurden) && MaximumSimultaneousHoldBurden >= 1.0 &&
               MaximumSimultaneousHoldBurden <= 8.0;
    }
};

struct ErgonomicsReview final
{
    double ComplexityScore = 0.0;
    double ReachabilityScore = 0.0;
    double RedundancyScore = 0.0;
    double OverallScore = 0.0;
    std::size_t DeviceOverloads = 0;
    std::size_t MissingSafetyFallbacks = 0;
    bool BrakeThrottleSeparated = false;
    bool PauseReachable = false;
    bool MenuBackReachable = false;
    bool OneHandedFriendly = false;
    bool Valid = false;
};

inline ErgonomicsReview ReviewErgonomics(const PersistedControlProfile& profile,
                                         ErgonomicsPolicy policy = {}) noexcept
{
    ErgonomicsReview review;
    if (!profile.Valid() || !policy.Valid()) return review;
    const auto analytics = AnalyzeBindings(profile.Bindings);
    if (!analytics.Valid) return review;
    for (std::size_t i = 1; i < analytics.DeviceBindingCounts.size(); ++i)
        if (analytics.DeviceBindingCounts[i] > policy.MaximumPrimaryBindingsPerDevice)
            ++review.DeviceOverloads;
    const auto brake = PrimaryBinding(profile.Bindings, ControlAction::Brake);
    const auto throttle = PrimaryBinding(profile.Bindings, ControlAction::Throttle);
    review.BrakeThrottleSeparated = brake && throttle && brake->Control != throttle->Control;
    review.PauseReachable = profile.Bindings.CountAction(ControlAction::Pause) > 0;
    review.MenuBackReachable = profile.Bindings.CountAction(ControlAction::MenuBack) > 0;
    for (ControlAction safety : {ControlAction::Brake, ControlAction::Pause, ControlAction::MenuBack})
    {
        const auto& coverage = analytics.Actions[static_cast<std::size_t>(safety)];
        if (coverage.DeviceKinds < policy.MinimumSafetyFallbackDevices)
            ++review.MissingSafetyFallbacks;
    }
    const double actionLoad = std::clamp(
        static_cast<double>(analytics.EnabledBindings) /
        static_cast<double>(std::max<std::size_t>(1, policy.MaximumPrimaryBindingsPerDevice * 2)),
        0.0, 1.0);
    review.ComplexityScore = Clamp01(1.0 - 0.6 * actionLoad - 0.2 *
        static_cast<double>(review.DeviceOverloads));
    review.ReachabilityScore = 1.0;
    if (policy.RequirePauseReachability && !review.PauseReachable) review.ReachabilityScore -= 0.4;
    if (policy.RequireMenuBackReachability && !review.MenuBackReachable) review.ReachabilityScore -= 0.4;
    if (policy.PreferSeparateBrakeAndThrottle && !review.BrakeThrottleSeparated) review.ReachabilityScore -= 0.2;
    review.ReachabilityScore = Clamp01(review.ReachabilityScore);
    review.RedundancyScore = Clamp01(1.0 - 0.25 * static_cast<double>(review.MissingSafetyFallbacks));
    review.OneHandedFriendly = profile.Accessibility.OneHandedLayout ||
        profile.Accessibility.HoldToToggle || profile.Accessibility.StickyMenuNavigation;
    review.OverallScore = Clamp01(0.35 * review.ComplexityScore +
                                  0.40 * review.ReachabilityScore +
                                  0.25 * review.RedundancyScore);
    review.Valid = true;
    return review;
}

} // namespace latebrake::controls
