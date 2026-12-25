#include "AI/RivalLandingHandback.h"

#include "AI/RivalRouteProgress.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
using Phase = RivalLandingPhase;
constexpr double GroundVerticalLimitCmS = 125.0;
constexpr double FlightStartVerticalCmS = 145.0;
constexpr double FlightPeakVerticalCmS = 175.0;
constexpr double FlightExcursionCm = 14.0;
constexpr double SettlingVerticalLimitCmS = 165.0;
constexpr double MaximumMotionResidualCm = 42.0;
constexpr double RestoreStart = 0.17;

bool ContactMatchesProbeCount(int probes, int traction) noexcept
{
    constexpr int acceptedTraction[] = {0, 0, 45, 75, 100};
    return probes >= 0 && probes <= 4 && acceptedTraction[probes] == traction;
}

bool Valid(const RivalLandingObservation& s) noexcept
{
    return s.PhysicsReady && s.ContactSampleLive && s.WorldFrame &&
        RivalRouteProgress::HasQualifiedFrameTime(s.FrameSeconds) &&
        std::isfinite(s.WorldZCm) && std::abs(s.WorldZCm) <= 10000000.0 &&
        std::isfinite(s.VerticalSpeedCmS) && std::abs(s.VerticalSpeedCmS) <= 16000.0 &&
        ContactMatchesProbeCount(s.AcceptedProbes, s.ContactTractionPercent);
}

RivalLandingDecision Output(PilotCommand command, Phase phase, double cap = 1.0) noexcept
{
    if (!command.Brake && !command.Arrived &&
        std::isfinite(command.Throttle) && command.Throttle >= 0.0 &&
        command.Throttle <= 1.0 && cap < 1.0)
        command.Throttle = std::min(command.Throttle, cap);
    return {command, phase, cap};
}
} // namespace

void RivalLandingHandback::ForgetEvent() noexcept
{
    ObservedFlight = Exhausted = false;
    FlightFrames = SettleFrames = 0;
    FlightOriginZ = PeakVerticalSpeed = 0.0;
    GroundTime = FlightTime = EventTime = SettleTime = RestoreTime = 0.0;
}

void RivalLandingHandback::Reset() noexcept
{
    LastWorldFrame = Placement = 0;
    LastZ = LastVerticalSpeed = 0.0;
    HasBaseline = false;
    ForgetEvent();
}

bool RivalLandingHandback::AcceptInput(const RivalLandingObservation& s) noexcept
{
    if (!s.WorldFrame || s.WorldFrame <= LastWorldFrame)
    {
        // A repeated/manual stale frame cannot lower the current watermark.
        HasBaseline = false;
        ForgetEvent();
        return false;
    }
    const bool nextFrame = LastWorldFrame && s.WorldFrame - LastWorldFrame == 1;
    const bool samePlacement = s.RivalPlacement == Placement;
    LastWorldFrame = s.WorldFrame;
    Placement = s.RivalPlacement;
    if (!Valid(s))
    {
        HasBaseline = false;
        ForgetEvent();
        return false;
    }

    const double displacement = s.WorldZCm - LastZ;
    const double estimated = (s.VerticalSpeedCmS + LastVerticalSpeed) * 0.5 * s.FrameSeconds;
    const bool continuous = HasBaseline && nextFrame && samePlacement &&
        std::abs(displacement - estimated) <= MaximumMotionResidualCm;
    LastZ = s.WorldZCm;
    LastVerticalSpeed = s.VerticalSpeedCmS;
    HasBaseline = true;
    if (!continuous)
        ForgetEvent();
    return continuous;
}

RivalLandingDecision RivalLandingHandback::Apply(
    PilotCommand command, const RivalLandingObservation& s) noexcept
{
    if (!s.Simulation)
    {
        Reset();
        return Output(command, Phase::Legacy);
    }
    if (!AcceptInput(s))
    {
        return Output(command, !HasBaseline ? Phase::Unavailable :
            (s.AcceptedProbes >= 2 ? Phase::Grounded : Phase::PossibleFlight));
    }

    const bool support = s.AcceptedProbes >= 2;
    const double dt = s.FrameSeconds;
    const double verticalSpeed = std::abs(s.VerticalSpeedCmS);
    if (Exhausted)
    {
        // Let original controls own a prolonged event. Don't re-arm from
        // oscillating unsupported samples until measurable support returns.
        if (!support || verticalSpeed > GroundVerticalLimitCmS)
        {
            GroundTime = 0.0;
            return Output(command, Phase::Expired);
        }
        GroundTime += dt;
        if (GroundTime < StableBeforeFlightSeconds)
            return Output(command, Phase::Expired);
        ForgetEvent();
        GroundTime = StableBeforeFlightSeconds;
        return Output(command, Phase::Grounded);
    }

    if (!ObservedFlight)
    {
        if (support)
        {
            FlightFrames = 0;
            FlightTime = PeakVerticalSpeed = 0.0;
            GroundTime = verticalSpeed <= GroundVerticalLimitCmS
                ? std::min(StableBeforeFlightSeconds, GroundTime + dt) : 0.0;
            return Output(command, Phase::Grounded);
        }
        if (GroundTime < StableBeforeFlightSeconds)
            return Output(command, Phase::PossibleFlight);
        if (!FlightFrames)
        {
            if (verticalSpeed < FlightStartVerticalCmS)
            {
                // A stationary one-probe/chassis edge is not an airborne
                // transition. Don't treat an eventual probe flicker as one.
                GroundTime = 0.0;
                return Output(command, Phase::PossibleFlight);
            }
            FlightOriginZ = s.WorldZCm - s.VerticalSpeedCmS * dt;
        }
        FlightFrames = std::min(3U, FlightFrames + 1U);
        FlightTime += dt;
        PeakVerticalSpeed = std::max(PeakVerticalSpeed, verticalSpeed);
        if (FlightFrames < 2 || FlightTime < FlightProofSeconds ||
            PeakVerticalSpeed < FlightPeakVerticalCmS ||
            std::abs(s.WorldZCm - FlightOriginZ) < FlightExcursionCm)
        {
            if (FlightTime > 0.32)
                ForgetEvent();
            return Output(command, Phase::PossibleFlight);
        }
        ObservedFlight = true;
        GroundTime = 0.0;
        EventTime = FlightTime;
    }
    else
    {
        EventTime += dt;
    }

    if (EventTime >= MaximumEventSeconds)
    {
        ForgetEvent();
        Exhausted = true;
        return Output(command, Phase::Expired);
    }
    if (!support)
    {
        // Neutralize before the next pawn probe/force pass. Even if this
        // exact base tick has first physical touchdown, smoothing cannot
        // feed it the previous rising airborne throttle request.
        SettleFrames = 0;
        SettleTime = RestoreTime = 0.0;
        return Output(command, Phase::NeutralInFlight, 0.0);
    }
    if (verticalSpeed > SettlingVerticalLimitCmS)
    {
        SettleFrames = 0;
        SettleTime = RestoreTime = 0.0;
        return Output(command, Phase::Settling, 0.0);
    }

    if (SettleFrames < MinimumLandingFrames || SettleTime < LandingSettleSeconds)
    {
        SettleFrames = std::min(MinimumLandingFrames, SettleFrames + 1U);
        SettleTime = std::min(LandingSettleSeconds, SettleTime + dt);
        if (SettleFrames < MinimumLandingFrames || SettleTime < LandingSettleSeconds)
            return Output(command, Phase::Settling, 0.0);
        return Output(command, Phase::ProgressiveReturn, RestoreStart);
    }

    RestoreTime = std::min(ThrottleReturnSeconds, RestoreTime + dt);
    if (RestoreTime >= ThrottleReturnSeconds)
    {
        ForgetEvent();
        GroundTime = StableBeforeFlightSeconds;
        return Output(command, Phase::Grounded);
    }
    const double progress = RestoreTime / ThrottleReturnSeconds;
    const double contactFraction = static_cast<double>(s.ContactTractionPercent) / 100.0;
    const double cap = std::min(std::lerp(RestoreStart, 1.0, progress),
                                std::lerp(contactFraction, 1.0, progress));
    return Output(command, Phase::ProgressiveReturn, cap);
}
} // namespace latebrake
