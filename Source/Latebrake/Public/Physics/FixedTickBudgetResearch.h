#pragma once
#include <algorithm>
#include <cstdint>
#include <limits>

namespace LateBrake::PhysicsResearch {
// Virtual simulation scheduler. Integer nanoseconds avoid repeated floating
// point rounding. No time is silently discarded; an overloaded caller must
// service backlog or explicitly reset the simulation session.
struct FixedTickParameters {
    std::uint64_t tickNs = 5'000'000;
    std::uint64_t maximumDebtNs = 2'000'000'000;
    std::uint32_t maximumTicksPerUpdate = 16;
};
struct FixedTickState {
    std::uint64_t debtNs = 0;
    std::uint64_t completedTicks = 0;
};
struct FixedTickPlan {
    bool valid = false;
    std::uint64_t availableNs = 0;
    std::uint32_t offeredTicks = 0;
    bool backlogAfterOffer = false;
};
struct FixedTickCompletion {
    bool valid = false;
    FixedTickState next{};
    bool interpolationReady = false;
    double interpolationAlpha = 0.0;
};
inline bool ValidFixedTickParameters(const FixedTickParameters& p) noexcept {
    return p.tickNs>=1'000 && p.tickNs<=100'000'000 &&
        p.maximumDebtNs>=p.tickNs && p.maximumDebtNs<=60'000'000'000ULL &&
        p.maximumTicksPerUpdate>0 && p.maximumTicksPerUpdate<=10000;
}
// Planning is read-only. Time enters the debt only on successful completion.
inline FixedTickPlan PlanFixedTicks(const FixedTickParameters& p,const FixedTickState& s,
                                    std::uint64_t elapsedNs) noexcept {
    if (!ValidFixedTickParameters(p) || s.debtNs>p.maximumDebtNs ||
        elapsedNs>p.maximumDebtNs-s.debtNs) return {};
    const auto available=s.debtNs+elapsedNs;
    const auto ready=available/p.tickNs;
    const auto ticks=std::min(ready,static_cast<std::uint64_t>(p.maximumTicksPerUpdate));
    if (ticks>std::numeric_limits<std::uint64_t>::max()-s.completedTicks) return {};
    return {true,available,static_cast<std::uint32_t>(ticks),ready>ticks};
}
// Commit only actual successful steps, including zero. Recompute from the
// original state and elapsed time rather than trusting a caller-edited plan.
inline FixedTickCompletion CompleteFixedTicks(const FixedTickParameters& p,
    const FixedTickState& s,std::uint64_t elapsedNs,std::uint32_t completed) noexcept {
    const auto plan=PlanFixedTicks(p,s,elapsedNs);
    if (!plan.valid || completed>plan.offeredTicks) return {};
    const auto debt=plan.availableNs-static_cast<std::uint64_t>(completed)*p.tickNs;
    const bool interpolate=debt<p.tickNs;
    return {true,{debt,s.completedTicks+completed},interpolate,
        interpolate?static_cast<double>(debt)/static_cast<double>(p.tickNs):0.0};
}
} // namespace LateBrake::PhysicsResearch
