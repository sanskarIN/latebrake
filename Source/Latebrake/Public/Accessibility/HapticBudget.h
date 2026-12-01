#pragma once

#include "Accessibility/AccessibilityPreferences.h"

#include <algorithm>
#include <cmath>

namespace latebrake::accessibility
{
struct HapticBudgetConfig final
{
    double maximumCombined = 1.0;
    double risePerSecond = 5.0;
    double fallPerSecond = 8.0;
    double impactReserve = 0.25;

    bool Valid() const noexcept
    {
        return std::isfinite(maximumCombined) &&
               maximumCombined > 0.0 &&
               maximumCombined <= 1.0 &&
               std::isfinite(risePerSecond) &&
               risePerSecond > 0.0 &&
               risePerSecond <= 50.0 &&
               std::isfinite(fallPerSecond) &&
               fallPerSecond > 0.0 &&
               fallPerSecond <= 50.0 &&
               std::isfinite(impactReserve) &&
               impactReserve >= 0.0 &&
               impactReserve <= maximumCombined;
    }
};

struct HapticBudgetState final
{
    HapticOutput output{};
    bool initialized = false;
};

inline HapticOutput ApplyHapticBudget(
    HapticBudgetState& state,
    HapticOutput requested,
    double deltaSeconds,
    HapticBudgetConfig config = {}) noexcept
{
    if (!config.Valid() ||
        !std::isfinite(deltaSeconds) ||
        deltaSeconds < 0.0 ||
        deltaSeconds > 1.0)
    {
        return state.initialized ? state.output : HapticOutput{};
    }
    requested.engine = std::clamp(requested.engine, 0.0, 1.0);
    requested.road = std::clamp(requested.road, 0.0, 1.0);
    requested.impact = std::clamp(requested.impact, 0.0, 1.0);

    const double impact = std::min(requested.impact, config.maximumCombined);
    const double nonImpactBudget =
        std::max(0.0, config.maximumCombined - std::max(impact, config.impactReserve));
    const double nonImpactDemand = requested.engine + requested.road;
    double engine = requested.engine;
    double road = requested.road;
    if (nonImpactDemand > nonImpactBudget && nonImpactDemand > 0.0)
    {
        const double scale = nonImpactBudget / nonImpactDemand;
        engine *= scale;
        road *= scale;
    }

    HapticOutput target{
        engine,
        road,
        impact,
        engine > 0.0 || road > 0.0 || impact > 0.0,
    };
    if (!state.initialized)
    {
        state.output = target;
        state.initialized = true;
        return state.output;
    }

    auto slew = [deltaSeconds, &config](double current, double desired) noexcept {
        const double rate = desired > current
            ? config.risePerSecond
            : config.fallPerSecond;
        const double step = rate * deltaSeconds;
        return current + std::clamp(desired - current, -step, step);
    };
    state.output.engine = slew(state.output.engine, target.engine);
    state.output.road = slew(state.output.road, target.road);
    state.output.impact = target.impact; // impacts are immediate, never delayed.
    state.output.active =
        state.output.engine > 0.0 ||
        state.output.road > 0.0 ||
        state.output.impact > 0.0;
    return state.output;
}

inline void ResetHapticBudget(HapticBudgetState& state) noexcept
{
    state = {};
}
} // namespace latebrake::accessibility
