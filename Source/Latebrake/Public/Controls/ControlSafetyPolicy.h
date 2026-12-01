#pragma once

#include "Controls/ControlAssistPolicy.h"
#include "Controls/ControlFocusSafety.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace latebrake::controls
{
struct ControlSafetyPolicy final
{
    double BrakeDominanceThreshold = 0.10;
    double MaximumCombinedPedal = 1.20;
    double MaximumSteeringWhenAirborne = 0.60;
    double MaximumThrottleWhenAirborne = 0.35;
    double NeutralWitnessThreshold = 0.05;
    bool BrakeDominatesThrottle = true;
    bool ClampAirborneInputs = true;
    bool ClearOnFocusLoss = true;
    bool RequireNeutralAfterContextChange = true;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Finite(BrakeDominanceThreshold) && BrakeDominanceThreshold >= 0.0 &&
               BrakeDominanceThreshold <= 1.0 && Finite(MaximumCombinedPedal) &&
               MaximumCombinedPedal >= 1.0 && MaximumCombinedPedal <= 2.0 &&
               Finite(MaximumSteeringWhenAirborne) && MaximumSteeringWhenAirborne >= 0.0 &&
               MaximumSteeringWhenAirborne <= 1.0 && Finite(MaximumThrottleWhenAirborne) &&
               MaximumThrottleWhenAirborne >= 0.0 && MaximumThrottleWhenAirborne <= 1.0 &&
               Finite(NeutralWitnessThreshold) && NeutralWitnessThreshold >= 0.0 &&
               NeutralWitnessThreshold <= 0.25;
    }
};

struct ControlSafetyInput final
{
    double Steering = 0.0;
    double Throttle = 0.0;
    double Brake = 0.0;
    bool Grounded = true;
    bool Focused = true;
    bool ContextAllowsDriving = true;
    bool NeutralWitnessRequired = false;
    bool Valid = false;
};

struct ControlSafetyOutput final
{
    double Steering = 0.0;
    double Throttle = 0.0;
    double Brake = 0.0;
    bool FocusSuppressed = false;
    bool ContextSuppressed = false;
    bool NeutralSuppressed = false;
    bool BrakeDominated = false;
    bool AirborneLimited = false;
    bool PedalClamped = false;
    bool Valid = false;
};

inline ControlSafetyOutput ApplyControlSafety(ControlSafetyInput input,
                                              ControlSafetyPolicy policy = {}) noexcept
{
    ControlSafetyOutput out;
    if (!input.Valid || !policy.Valid() || !Finite(input.Steering) ||
        !Finite(input.Throttle) || !Finite(input.Brake)) return out;
    out.Steering = ClampSigned(input.Steering);
    out.Throttle = Clamp01(input.Throttle);
    out.Brake = Clamp01(input.Brake);

    if (!input.Focused && policy.ClearOnFocusLoss)
    {
        out.Steering = 0.0;
        out.Throttle = 0.0;
        out.Brake = 0.0;
        out.FocusSuppressed = true;
        out.Valid = true;
        return out;
    }
    if (!input.ContextAllowsDriving)
    {
        out.Steering = 0.0;
        out.Throttle = 0.0;
        out.Brake = 0.0;
        out.ContextSuppressed = true;
        out.Valid = true;
        return out;
    }
    if (input.NeutralWitnessRequired && policy.RequireNeutralAfterContextChange)
    {
        const bool neutral = std::abs(out.Steering) <= policy.NeutralWitnessThreshold &&
                             out.Throttle <= policy.NeutralWitnessThreshold &&
                             out.Brake <= policy.NeutralWitnessThreshold;
        if (!neutral)
        {
            out.Steering = 0.0;
            out.Throttle = 0.0;
            out.Brake = 0.0;
            out.NeutralSuppressed = true;
            out.Valid = true;
            return out;
        }
    }
    if (policy.BrakeDominatesThrottle && out.Brake >= policy.BrakeDominanceThreshold &&
        out.Throttle > 0.0)
    {
        out.Throttle *= std::max(0.0, 1.0 - out.Brake);
        out.BrakeDominated = true;
    }
    const double pedal = out.Throttle + out.Brake;
    if (pedal > policy.MaximumCombinedPedal)
    {
        const double scale = policy.MaximumCombinedPedal / pedal;
        out.Throttle *= scale;
        out.Brake *= scale;
        out.PedalClamped = true;
    }
    if (!input.Grounded && policy.ClampAirborneInputs)
    {
        out.Steering = std::clamp(out.Steering,
            -policy.MaximumSteeringWhenAirborne, policy.MaximumSteeringWhenAirborne);
        out.Throttle = std::min(out.Throttle, policy.MaximumThrottleWhenAirborne);
        out.AirborneLimited = true;
    }
    out.Valid = Finite(out.Steering) && Finite(out.Throttle) && Finite(out.Brake);
    return out;
}

struct SafetyInvariantReview final
{
    bool SteeringBounded = false;
    bool PedalsBounded = false;
    bool BrakeNotReduced = false;
    bool ThrottleNotIncreased = false;
    bool NoDrivingWhenSuppressed = false;
    bool Valid = false;
};

inline SafetyInvariantReview ReviewSafetyInvariants(const ControlSafetyInput& input,
                                                    const ControlSafetyOutput& output) noexcept
{
    SafetyInvariantReview review;
    if (!input.Valid || !output.Valid) return review;
    review.SteeringBounded = std::abs(output.Steering) <= 1.0 + ControlEpsilon;
    review.PedalsBounded = output.Throttle >= -ControlEpsilon && output.Throttle <= 1.0 + ControlEpsilon &&
                          output.Brake >= -ControlEpsilon && output.Brake <= 1.0 + ControlEpsilon;
    review.BrakeNotReduced = output.Brake + ControlEpsilon >= 0.0;
    review.ThrottleNotIncreased = output.Throttle <= Clamp01(input.Throttle) + ControlEpsilon;
    const bool suppressed = output.FocusSuppressed || output.ContextSuppressed || output.NeutralSuppressed;
    review.NoDrivingWhenSuppressed = !suppressed ||
        (std::abs(output.Steering) <= ControlEpsilon && output.Throttle <= ControlEpsilon &&
         output.Brake <= ControlEpsilon);
    review.Valid = review.SteeringBounded && review.PedalsBounded && review.BrakeNotReduced &&
                   review.ThrottleNotIncreased && review.NoDrivingWhenSuppressed;
    return review;
}

} // namespace latebrake::controls
