#include "AI/RivalObservedSectorPace.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace latebrake
{
namespace
{
using Phase = ObservedSectorPhase;
constexpr double NearestAnchorCm = 90.0;
constexpr double FurthestAnchorCm = 2375.0;
constexpr double ReservedApproachCm = 135.0;
constexpr double SpeedMarginCmS = 115.0;
constexpr double ProfileSpeedScale = 1.08;
constexpr double AdvisoryDecelFraction = 0.52;
constexpr double MaximumAdvisoryDecel = 1150.0;
constexpr double MinimumPaceCmS = 330.0;
constexpr double MaximumPaceCmS = 7300.0;
constexpr double HandbackRatePerSecond = 1.65;

bool ValidCommand(PilotCommand p) noexcept
{
    return std::isfinite(p.Throttle) && p.Throttle >= 0.0 && p.Throttle <= 1.0 &&
        std::isfinite(p.Steering) && std::abs(p.Steering) <= 1.0;
}

RivalObservedSectorDecision Preserved(PilotCommand p, Phase state,
    RivalMeasuredSectorLimit limit = {}) noexcept
{
    return {p, state, limit, 1.0};
}
} // namespace

RivalMeasuredSectorLimit PlanMeasuredSectorPace(const RivalSectorPaceProfile& profile,
    const RivalSectorMotion& motion, double safeDeceleration) noexcept
{
    if (!profile.Ready || !IsCircuitGate(profile.Sector) || profile.CleanVisits < 2 ||
        !motion.Available || !motion.Interior ||
        !std::isfinite(motion.Phase) || motion.Phase < 0.0 || motion.Phase > 1.0 ||
        !std::isfinite(motion.LengthCm) || motion.LengthCm < 3200.0 || motion.LengthCm > 6200.0 ||
        !std::isfinite(motion.ForwardCmS) || motion.ForwardCmS <= 0.0 || motion.ForwardCmS > 9000.0 ||
        !std::isfinite(safeDeceleration) || safeDeceleration < 1.0 || safeDeceleration > 3000.0)
        return {};

    RivalMeasuredSectorLimit best{};
    double advisory = std::numeric_limits<double>::infinity();
    unsigned candidates = 0;
    for (unsigned i = 0; i < RivalSectorLandmarks.size(); ++i)
    {
        const double distance = (RivalSectorLandmarks[i] - motion.Phase) * motion.LengthCm;
        if (distance < NearestAnchorCm) continue;
        if (distance > FurthestAnchorCm || candidates >= 2) break;
        ++candidates;
        const double measured = profile.PaceCmS[i];
        if (!std::isfinite(measured) || measured < MinimumPaceCmS || measured > MaximumPaceCmS)
            return {};

        // Propagate each upcoming observed pace backward over the real
        // authored distance. Keep the most restrictive of the first two
        // usable landmarks, including a reserve and reduced brake authority.
        const double target = measured * ProfileSpeedScale;
        const double runway = std::max(0.0, distance - ReservedApproachCm);
        const double decel = std::min(MaximumAdvisoryDecel,
            safeDeceleration * AdvisoryDecelFraction);
        const double compatible = std::sqrt(target * target + 2.0 * decel * runway);
        if (compatible < advisory)
        {
            advisory = compatible;
            best = {true, i, distance, advisory, 1.0};
        }
    }

    if (!best.Available || motion.ForwardCmS <= best.AdvisorySpeedCmS + SpeedMarginCmS)
        return best;
    const double overshoot = motion.ForwardCmS - best.AdvisorySpeedCmS - SpeedMarginCmS;
    // Mild evidence is a soft lift, not a sudden fictional brake event.
    // No caps may be interpreted as commanding a minimum speed.
    best.ThrottleCeiling = 1.0 - 0.74 * std::clamp(overshoot / 700.0, 0.0, 1.0);
    return best;
}

void RivalObservedSectorPace::ClearMeter() noexcept
{
    HasCap = false;
    ActiveAnchor = 0;
    Overrun = ClearSeconds = 0.0;
    Cap = 1.0;
}

void RivalObservedSectorPace::Reset() noexcept
{
    Evidence.Reset();
    ActiveEpoch = {};
    ActiveSector = -1;
    ClearMeter();
}

void RivalObservedSectorPace::OnVerifiedBoundary(const RivalVerifiedSectorBoundary& event) noexcept
{
    Evidence.OnVerifiedBoundary(event);
    ActiveEpoch = event.Epoch;
    ActiveSector = event.VerifiedSuccessor;
    ClearMeter();
}

RivalObservedSectorDecision RivalObservedSectorPace::Apply(
    PilotCommand incoming, const RivalSectorPaceFrame& frame) noexcept
{
    if (!frame.Simulation)
    {
        Reset();
        return Preserved(incoming, Phase::Legacy);
    }
    if (frame.Epoch != ActiveEpoch || frame.NextGate != ActiveSector)
        ClearMeter();

    const auto motion = Evidence.Observe(frame);
    if (frame.Busy || !ValidCommand(incoming) || incoming.Brake || incoming.Arrived)
    {
        // Official, emergency, ordinary route braking, or a tighter
        // existing tactical owner always makes this advisory inactive.
        ClearMeter();
        return Preserved(incoming, Phase::Busy);
    }
    if (!motion.Available || !motion.Interior || !Evidence.EligibleCurrentVisit(frame.NextGate))
    {
        ClearMeter();
        return Preserved(incoming, Phase::Unavailable);
    }

    const auto profile = Evidence.Profile(frame.NextGate);
    if (!profile.Ready)
    {
        ClearMeter();
        return Preserved(incoming, Phase::InsufficientHistory);
    }
    const auto limit = PlanMeasuredSectorPace(profile, motion, frame.SafeDeceleration);
    if (!limit.Available)
    {
        ClearMeter();
        return Preserved(incoming, Phase::Clear);
    }

    Phase state = Phase::Metering;
    if (limit.ThrottleCeiling < 1.0)
    {
        ClearSeconds = 0.0;
        if (!HasCap)
        {
            if (limit.AnchorIndex != ActiveAnchor)
            {
                ActiveAnchor = limit.AnchorIndex;
                Overrun = 0.0;
            }
            Overrun = std::min(ConfirmOverrunSeconds, Overrun + frame.FrameSeconds);
            if (Overrun < ConfirmOverrunSeconds)
                return Preserved(incoming, Phase::Confirming, limit);
        }
        HasCap = true;
        Cap = std::min(Cap, limit.ThrottleCeiling);
    }
    else
    {
        Overrun = 0.0;
        if (!HasCap)
            return Preserved(incoming, Phase::Clear, limit);
        ClearSeconds = std::min(StableClearSeconds, ClearSeconds + frame.FrameSeconds);
        if (ClearSeconds >= StableClearSeconds)
        {
            Cap = std::min(1.0, Cap + HandbackRatePerSecond * frame.FrameSeconds);
            if (Cap >= 1.0)
            {
                ClearMeter();
                return Preserved(incoming, Phase::Clear, limit);
            }
        }
        state = Phase::Handback;
    }

    // The live caller also caps positive smoothing history. Even when
    // another owner already requested less raw throttle, this visit might
    // have had residual filtered drive removed and cannot be a reference.
    if (Cap < 1.0)
        Evidence.ExcludeAssistedVisit();
    incoming.Throttle = std::min(incoming.Throttle, Cap);
    return {incoming, state, limit, Cap};
}
} // namespace latebrake
