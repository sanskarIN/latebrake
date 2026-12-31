#include "AI/RivalLeaderBrakeWave.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
using Phase = LeaderBrakeWavePhase;
constexpr double MinimumSupportedDeceleration = 80.0;
constexpr double MaximumSupportedDeceleration = 3000.0;
constexpr double MaxForecastLeaderDeceleration = 2300.0;
constexpr double ExtraBumperMarginCm = 235.0;
constexpr double ExistingHeadwayMarginSeconds = 0.80;
constexpr double AdditionalStopFraction = 0.78;
constexpr double MinConstantClearanceExcessCm = 45.0;
constexpr double MinExtraLossCm = 130.0;
constexpr double MinNewShortageCm = 35.0;
constexpr double MaximumProjectionSpeed = 8500.0;

bool Valid(PilotCommand c) noexcept
{
    return std::isfinite(c.Throttle) && c.Throttle >= 0.0 && c.Throttle <= 1.0 &&
        std::isfinite(c.Steering) && std::abs(c.Steering) <= 1.0;
}

RivalLeaderBrakeWaveDecision Preserve(PilotCommand c, Phase phase) noexcept
{
    return {c, phase, {}, 1.0};
}
} // namespace

RivalBrakeWaveForecast ForecastLeaderBrakeWave(
    const RivalLeaderDeceleration& e, double safeDeceleration) noexcept
{
    if (e.State != LeaderDecelerationState::Confirmed ||
        !std::isfinite(safeDeceleration) ||
        safeDeceleration < MinimumSupportedDeceleration || safeDeceleration > MaximumSupportedDeceleration ||
        !std::isfinite(e.BumperGapCm) || e.BumperGapCm < 1.0 || e.BumperGapCm > 6000.0 ||
        !std::isfinite(e.RivalForwardCmS) || e.RivalForwardCmS <= 0.0 ||
        e.RivalForwardCmS > MaximumProjectionSpeed || !std::isfinite(e.LeaderForwardCmS) ||
        e.LeaderForwardCmS <= 0.0 || e.LeaderForwardCmS > MaximumProjectionSpeed ||
        !std::isfinite(e.MeasuredDecelerationCmS2) || e.MeasuredDecelerationCmS2 < 1.0 ||
        !std::isfinite(e.ObservedSeconds) ||
        e.ObservedSeconds < RivalLeaderDecelerationEvidence::MinimumEvidenceSeconds)
        return {};

    const double horizon = std::clamp(0.58 + e.RivalForwardCmS / 2900.0, 0.72, 1.15);
    const double leadDecel = std::min(MaxForecastLeaderDeceleration, e.MeasuredDecelerationCmS2);
    const double coastTravel = e.LeaderForwardCmS * horizon;
    // A stopped player cannot continue translating backwards in this
    // braking model. Integrate only until the forecast reaches zero.
    const double moving = std::min(horizon, e.LeaderForwardCmS / leadDecel);
    const double brakingTravel = e.LeaderForwardCmS * moving - 0.5 * leadDecel * moving * moving;
    const double leadAtEnd = std::max(0.0, e.LeaderForwardCmS - leadDecel * moving);
    const double ourTravel = e.RivalForwardCmS * horizon;
    const double steadyGap = e.BumperGapCm + coastTravel - ourTravel;
    const double reducedGap = e.BumperGapCm + brakingTravel - ourTravel;

    const double ordinaryReserve = ExtraBumperMarginCm + e.RivalForwardCmS * ExistingHeadwayMarginSeconds;
    const double newClosingSpeed = std::max(0.0, e.RivalForwardCmS - leadAtEnd);
    const double slipReserve = ExtraBumperMarginCm + newClosingSpeed * newClosingSpeed /
        (2.0 * safeDeceleration * AdditionalStopFraction);
    const double needed = std::max(ordinaryReserve, slipReserve);

    RivalBrakeWaveForecast out{true, false, horizon, steadyGap, reducedGap, needed, 1.0};
    // The constant-velocity predicate remains the earlier headway owner's
    // responsibility. This policy only covers the additional risk sourced
    // from measured braking, never a static close or steady lead car.
    if (steadyGap - ordinaryReserve < MinConstantClearanceExcessCm ||
        steadyGap - reducedGap < MinExtraLossCm ||
        needed - reducedGap < MinNewShortageCm)
        return out;

    const double amount = std::clamp((needed - reducedGap - MinNewShortageCm) / 620.0, 0.0, 1.0);
    out.ExtraRisk = true;
    out.ThrottleCeiling = 0.81 - 0.59 * amount;
    return out;
}

void RivalLeaderBrakeWave::ReleaseImmediately() noexcept
{
    HasLift = false;
    Ceiling = 1.0;
    CoherentClearSeconds = 0.0;
}

void RivalLeaderBrakeWave::Reset() noexcept
{
    Evidence.Reset();
    ReleaseImmediately();
}

RivalLeaderBrakeWaveDecision RivalLeaderBrakeWave::Apply(
    PilotCommand command, const RivalLeaderDecelerationSample& input) noexcept
{
    const auto evidence = Evidence.Observe(input);
    if (evidence.State == LeaderDecelerationState::Legacy)
    {
        ReleaseImmediately();
        return Preserve(command, Phase::Legacy);
    }
    if (!evidence.HasQualifiedLane() || command.Brake || command.Arrived || !Valid(command) ||
        !std::isfinite(input.Motion.SafeDeceleration) ||
        input.Motion.SafeDeceleration < MinimumSupportedDeceleration ||
        input.Motion.SafeDeceleration > MaximumSupportedDeceleration)
    {
        ReleaseImmediately();
        return Preserve(command, Phase::Unavailable);
    }

    const double dt = input.Motion.FrameSeconds;
    const auto forecast = ForecastLeaderBrakeWave(evidence, input.Motion.SafeDeceleration);
    if (evidence.State == LeaderDecelerationState::Confirmed && !forecast.Available)
    {
        ReleaseImmediately();
        return Preserve(command, Phase::Unavailable);
    }

    Phase phase = Phase::Steady;
    if (forecast.ExtraRisk)
    {
        HasLift = true;
        CoherentClearSeconds = 0.0;
        Ceiling = std::min(Ceiling, forecast.ThrottleCeiling);
        phase = Phase::Lift;
    }
    else if (HasLift)
    {
        if (evidence.State == LeaderDecelerationState::Forming)
        {
            // Same still-measured braking leader: a transient derivative
            // interval does not assert roadway clearance or bank its time.
            CoherentClearSeconds = 0.0;
            phase = Phase::ClearDwell;
        }
        else
        {
            CoherentClearSeconds = std::min(QuietClearSeconds, CoherentClearSeconds + dt);
            if (CoherentClearSeconds < QuietClearSeconds)
                phase = Phase::ClearDwell;
            else
            {
                Ceiling = std::min(1.0, Ceiling + LiftReleaseRatePerSecond * dt);
                if (Ceiling >= 1.0)
                    ReleaseImmediately();
                else
                    phase = Phase::Handback;
            }
        }
    }
    else if (evidence.State == LeaderDecelerationState::Forming)
        phase = Phase::Gathering;

    command.Throttle = std::min(command.Throttle, Ceiling);
    return {command, phase, forecast, Ceiling};
}
} // namespace latebrake
