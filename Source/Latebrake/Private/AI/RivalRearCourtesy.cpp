#include "AI/RivalRearCourtesy.h"

#include "AI/FleetLineAim.h"
#include "AI/RivalRouteProgress.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace latebrake
{
namespace
{
using Phase = RivalRearCourtesyPhase;
constexpr double EntryCornerRunwayCm = 3100.0;
constexpr double RetireCornerRunwayCm = 1900.0;
constexpr double SlabEntryBufferCm = 650.0;
constexpr double MinimumStraightLengthCm = 4800.0;
constexpr double MinRivalSpeed = 500.0;
constexpr double MaxRivalSpeed = 2450.0;
constexpr double NearRearLimitCm = -1450.0;
constexpr double FarRearLimitCm = -2950.0;
constexpr double MinimumClosing = 300.0;
constexpr double MaximumClosing = 1150.0;
constexpr double EntryMaximumLateralCm = 200.0;
constexpr double LateralClearanceCm = 395.0;
constexpr double LongitudinalClearanceCm = 915.0;
constexpr double ClearAheadCm = 1100.0;
constexpr double ClearFallenBackCm = -2650.0;
constexpr double ForecastSeconds = 0.75;
constexpr double LookAheadCm = 1150.0;
constexpr double ReturnCenterToleranceCm = 65.0;
constexpr double ReturnLateralTolerance = 110.0;
constexpr double MaxHeadingErrorDegrees = 16.0;
constexpr double MaxSteering = 0.38;
constexpr double CourtesyThrottleCap = 0.53;

bool FinitePoint(CircuitPoint point) noexcept
{
    return std::isfinite(point.X) && std::isfinite(point.Y);
}

bool ValidMotion(const RivalPassSample& motion) noexcept
{
    return motion.Qualified && motion.Paved && IsCircuitGate(motion.NextGate) &&
        RivalRouteProgress::HasQualifiedFrameTime(motion.DeltaSeconds) &&
        FinitePoint(motion.Rival) && FinitePoint(motion.Player) &&
        std::isfinite(motion.RivalHeadingRadians) &&
        std::abs(motion.RivalHeadingRadians) <= 2.0 * std::numbers::pi &&
        std::hypot(motion.RivalVelocityX, motion.RivalVelocityY) <= 10000.0 &&
        std::hypot(motion.PlayerVelocityX, motion.PlayerVelocityY) <= 10000.0;
}

double Dot(CircuitPoint axis, double x, double y) noexcept
{
    return x * axis.X + y * axis.Y;
}

struct RoadMotion final
{
    double RivalAlong;
    double RivalLateral;
    double RelativeAlong;
    double PlayerLateral;
    double RelativeAlongSpeed;
    double RivalLateralSpeed;
    double PlayerLateralSpeed;
    double RivalForwardSpeed;
};

RoadMotion Project(const FleetIncomingStraight& road, const RivalPassSample& s) noexcept
{
    return {
        FleetLaneAlong(road, s.Rival), FleetLaneLateral(road, s.Rival),
        FleetLaneAlong(road, s.Player) - FleetLaneAlong(road, s.Rival),
        FleetLaneLateral(road, s.Player),
        Dot(road.Forward, s.PlayerVelocityX - s.RivalVelocityX,
            s.PlayerVelocityY - s.RivalVelocityY),
        Dot(road.Right, s.RivalVelocityX, s.RivalVelocityY),
        Dot(road.Right, s.PlayerVelocityX, s.PlayerVelocityY),
        Dot(road.Forward, s.RivalVelocityX, s.RivalVelocityY)
    };
}

bool LaneClear(const RoadMotion& m, double lane) noexcept
{
    const double futureAlong = m.RelativeAlong + m.RelativeAlongSpeed * ForecastSeconds;
    if (std::max(m.RelativeAlong, futureAlong) < -LongitudinalClearanceCm ||
        std::min(m.RelativeAlong, futureAlong) > LongitudinalClearanceCm)
        return true;

    // Conservative swept intervals, not two point samples. Include actual
    // sideways drift as well as the intended steering corridor; cancellation
    // cannot assume the car instantly achieves its requested lane center.
    const double futurePlayer = m.PlayerLateral + m.PlayerLateralSpeed * ForecastSeconds;
    const double futureRival = m.RivalLateral + m.RivalLateralSpeed * ForecastSeconds;
    const double corridorLow = std::min({m.RivalLateral, futureRival, lane});
    const double corridorHigh = std::max({m.RivalLateral, futureRival, lane});
    const double playerLow = std::min(m.PlayerLateral, futurePlayer);
    const double playerHigh = std::max(m.PlayerLateral, futurePlayer);
    return playerHigh < corridorLow - LateralClearanceCm ||
           playerLow > corridorHigh + LateralClearanceCm;
}

bool QualifiedReturn(const RoadMotion& m) noexcept
{
    const double futureAlong = m.RelativeAlong + m.RelativeAlongSpeed * ForecastSeconds;
    const bool passedAhead = std::min(m.RelativeAlong, futureAlong) >= ClearAheadCm;
    const bool fellAway = std::max(m.RelativeAlong, futureAlong) <= ClearFallenBackCm &&
        m.RelativeAlongSpeed <= 0.0;
    return (passedAhead || fellAway) && LaneClear(m, 0.0);
}

bool SafeTarget(const FleetIncomingStraight& road, const RoadMotion& m, double lane) noexcept
{
    const CircuitPose target{FleetLaneWorld(road, m.RivalAlong + LookAheadCm, lane),
                             road.Heading};
    return FleetLanePoseFitsSlab(target, road.Slab) && LaneClear(m, lane);
}

RivalRearCourtesyDecision Stop(Phase phase) noexcept
{
    return {{0.0, 0.0, true, false}, phase, 0.0};
}

RivalRearCourtesyDecision Guide(PilotCommand upstream, const RivalPassSample& sample,
        const FleetIncomingStraight& road, const RoadMotion& motion,
        double lane, Phase phase) noexcept
{
    const auto target = FleetLaneWorld(road, motion.RivalAlong + LookAheadCm, lane);
    const auto turn = PlanRivalTurn(sample.Rival.X, sample.Rival.Y,
        sample.RivalHeadingRadians, motion.RivalForwardSpeed,
        target.X, target.Y, 440.0, false);
    if (turn.Brake || turn.Arrived)
        return Stop(Phase::WaitingForClearance);
    upstream.Steering = std::clamp(turn.Steering, -MaxSteering, MaxSteering);
    upstream.Throttle = std::min(upstream.Throttle, CourtesyThrottleCap);
    return {upstream, phase, lane};
}
} // namespace

void RivalRearCourtesy::ClearProgress() noexcept
{
    Side = 0.0;
    EntrySeconds = 0.0;
    ClearSeconds = 0.0;
    MovingSeconds = 0.0;
}

void RivalRearCourtesy::Reset() noexcept
{
    Gate = -1;
    Actor = 0;
    Placement = 0;
    Phase = RivalRearCourtesyPhase::Idle;
    ClearProgress();
}

bool RivalRearCourtesy::OwnsLane() const noexcept
{
    using P = RivalRearCourtesyPhase;
    return Phase == P::Holding || Phase == P::Returning || Phase == P::WaitingForClearance;
}

RivalRearCourtesyDecision RivalRearCourtesy::Apply(PilotCommand upstream,
    const RivalRearCourtesySample& s) noexcept
{
    using P = RivalRearCourtesyPhase;
    if (!s.Simulation)
    {
        Reset();
        return {upstream, Phase, 0.0};
    }
    if (Gate != s.Motion.NextGate)
    {
        Reset();
        Gate = s.Motion.NextGate;
    }
    if (Phase == P::Retired)
        return {upstream, Phase, 0.0};
    if (upstream.Brake || upstream.Arrived || s.HigherPriorityManeuver)
    {
        // Existing emergency, corner, pass-return and off-pavement authority
        // beat courtesy. A committed move must requalify before it resumes.
        Phase = OwnsLane() ? P::WaitingForClearance : P::Idle;
        EntrySeconds = ClearSeconds = 0.0;
        return {upstream, Phase, 0.0};
    }

    const bool qualified = s.PlayerActor != 0 && s.Grounded && s.FreshTraffic &&
        ValidMotion(s.Motion) && std::isfinite(upstream.Throttle) &&
        upstream.Throttle >= 0.0 && upstream.Throttle <= 1.0 &&
        std::isfinite(upstream.Steering) && std::abs(upstream.Steering) <= 1.0;
    const bool rebase = Actor != s.PlayerActor || Placement != s.PlayerPlacement;
    if (!qualified || rebase)
    {
        Actor = s.PlayerActor;
        Placement = s.PlayerPlacement;
        EntrySeconds = ClearSeconds = 0.0;
        if (OwnsLane())
        {
            Phase = P::WaitingForClearance;
            return Stop(Phase);
        }
        Phase = P::Idle;
        return {upstream, Phase, 0.0};
    }

    const auto road = DescribeFleetIncomingStraight(Gate);
    const auto m = Project(road, s.Motion);
    const auto rivalPose = CircuitPose{s.Motion.Rival,
        s.Motion.RivalHeadingRadians * 180.0 / std::numbers::pi};
    const bool owned = OwnsLane();
    const bool onAuthoredSlab = m.RivalAlong >= -road.LengthCm + SlabEntryBufferCm &&
        m.RivalAlong < 0.0 && road.LengthCm >= MinimumStraightLengthCm &&
        m.RivalForwardSpeed >= 0.0 &&
        std::abs(std::remainder(rivalPose.HeadingDegrees - road.Heading, 360.0))
            <= MaxHeadingErrorDegrees && FleetLanePoseFitsSlab(rivalPose, road.Slab);
    if (!onAuthoredSlab)
    {
        // Authored corner/shoulder authority takes over; never extend a
        // courtesy lane into the next road or past the true gate.
        Phase = owned ? P::Retired : P::Idle;
        ClearProgress();
        return {upstream, Phase, 0.0};
    }

    if (m.RivalAlong > -RetireCornerRunwayCm)
    {
        if (owned && !QualifiedReturn(m) && !LaneClear(m, 0.0))
        {
            Phase = P::WaitingForClearance;
            return Stop(Phase);
        }
        Phase = owned ? P::Retired : P::Idle;
        return {upstream, Phase, 0.0};
    }

    if (!owned)
    {
        const double rivalRelativeSide = m.PlayerLateral - m.RivalLateral;
        const double side = m.PlayerLateral + m.PlayerLateralSpeed * ForecastSeconds <= 0.0
            ? 1.0 : -1.0;
        const CircuitPose actualPlayer{s.Motion.Player, s.PlayerHeadingDegrees};
        const bool alignedPlayer = std::isfinite(s.PlayerHeadingDegrees) &&
            std::abs(std::remainder(s.PlayerHeadingDegrees - road.Heading, 360.0)) <=
                MaxHeadingErrorDegrees &&
            FleetLanePoseFitsSlab(actualPlayer, road.Slab);
        const bool realApproach = alignedPlayer &&
            m.RivalAlong <= -EntryCornerRunwayCm &&
            m.RivalForwardSpeed >= MinRivalSpeed && m.RivalForwardSpeed <= MaxRivalSpeed &&
            std::abs(m.RivalLateral) <= EntryMaximumLateralCm &&
            std::abs(rivalRelativeSide) <= EntryMaximumLateralCm &&
            m.RelativeAlong >= FarRearLimitCm && m.RelativeAlong <= NearRearLimitCm &&
            m.RelativeAlongSpeed >= MinimumClosing && m.RelativeAlongSpeed <= MaximumClosing &&
            SafeTarget(road, m, side * LaneOffsetCm);
        if (!realApproach)
        {
            Phase = P::Idle;
            ClearProgress();
            return {upstream, Phase, 0.0};
        }
        if (Phase != P::Qualifying || Side != side)
        {
            Phase = P::Qualifying;
            Side = side;
            EntrySeconds = 0.0;
            return {upstream, Phase, 0.0};
        }
        EntrySeconds = std::min(EntryDwellSeconds, EntrySeconds + s.Motion.DeltaSeconds);
        if (EntrySeconds < EntryDwellSeconds)
            return {upstream, Phase, 0.0};
        Phase = P::Holding;
    }

    const bool clearToReturn = QualifiedReturn(m) && SafeTarget(road, m, 0.0);
    if (clearToReturn)
        ClearSeconds = std::min(ClearDwellSeconds, ClearSeconds + s.Motion.DeltaSeconds);
    else
        ClearSeconds = 0.0;
    if (Phase == P::Returning && !clearToReturn)
        Phase = P::WaitingForClearance;
    if (ClearSeconds >= ClearDwellSeconds)
        Phase = P::Returning;
    if (Phase == P::Returning && std::abs(m.RivalLateral) <= ReturnCenterToleranceCm &&
        std::abs(m.RivalLateralSpeed) <= ReturnLateralTolerance)
    {
        Phase = P::Retired;
        return {upstream, Phase, 0.0};
    }

    const bool returning = Phase == P::Returning;
    MovingSeconds = std::min(MaximumMovingSeconds, MovingSeconds + s.Motion.DeltaSeconds);
    if (!returning && (Phase == P::WaitingForClearance ||
        MovingSeconds >= MaximumMovingSeconds || !SafeTarget(road, m, Side * LaneOffsetCm)))
    {
        Phase = P::WaitingForClearance;
        return Stop(Phase);
    }
    const auto guide = Guide(upstream, s.Motion, road, m,
        returning ? 0.0 : Side * LaneOffsetCm, Phase);
    Phase = guide.Phase;
    return guide;
}
} // namespace latebrake
