#include "AI/RivalPassReturnStrategy.h"

#include "AI/FleetLineAim.h"
#include "AI/RivalRouteProgress.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace latebrake
{
namespace
{
constexpr double MinRunwayCm = 2200.0;
constexpr double ClearRearGapCm = 720.0;
constexpr double ForecastRearGapCm = 620.0;
constexpr double RearForecastSeconds = 0.65;
constexpr double HoldLaneHalfWidthCm = 305.0;
constexpr double HoldLaneLongitudinalCm = 850.0;
constexpr double MaximumReturnSteering = 0.45;

bool ValidCommand(PilotCommand p) noexcept
{
    return std::isfinite(p.Throttle) && p.Throttle >= 0.0 &&
        p.Throttle <= 1.0 && std::isfinite(p.Steering) &&
        std::abs(p.Steering) <= 1.0;
}

bool FinitePoint(CircuitPoint p) noexcept
{
    return std::isfinite(p.X) && std::isfinite(p.Y);
}

double Project(double vx, double vy, CircuitPoint axis) noexcept
{
    return vx * axis.X + vy * axis.Y;
}

// A crossing can enter and then exit the hold corridor within a single
// forecast. Test the interval's entire lateral range, with stationary and
// moving players treated consistently. This is a screen, not a contact model.
bool PlayerEnteringHold(double rearGap, double rearClosing,
                         double fromLane, double relativeLateral) noexcept
{
    const double nearGap =
        std::min(rearGap, rearGap - rearClosing * RearForecastSeconds);
    const double endSide = fromLane + relativeLateral * RearForecastSeconds;
    return nearGap < HoldLaneLongitudinalCm &&
        std::min(fromLane, endSide) < HoldLaneHalfWidthCm &&
        std::max(fromLane, endSide) > -HoldLaneHalfWidthCm;
}

RivalPassReturnDecision BrakeAndRetire() noexcept
{
    return {{}, RivalPassReturnPhase::Aborted};
}

bool ValidMotion(const RivalPassSample& s) noexcept
{
    return IsCircuitGate(s.NextGate) && s.Qualified && s.Paved &&
        RivalRouteProgress::HasQualifiedFrameTime(s.DeltaSeconds) &&
        FinitePoint(s.Rival) && FinitePoint(s.Player) &&
        std::isfinite(s.RivalHeadingRadians) &&
        std::abs(s.RivalHeadingRadians) <= std::numbers::pi * 2.0 &&
        std::hypot(s.PlayerVelocityX, s.PlayerVelocityY) <= 10000.0 &&
        std::hypot(s.RivalVelocityX, s.RivalVelocityY) <= 10000.0;
}
} // namespace

void RivalPassReturnStrategy::Reset() noexcept
{
    Gate = -1;
    Phase = RivalPassReturnPhase::Legacy;
    CommittedLane = 0.0;
    TargetLane = 0.0;
    ClearSeconds = 0.0;
    PhaseSeconds = 0.0;
    ReturnSeconds = 0.0;
}

void RivalPassReturnStrategy::Cancel() noexcept
{
    if (Gate >= 0 && Phase != RivalPassReturnPhase::Legacy &&
        Phase != RivalPassReturnPhase::Completed)
        Phase = RivalPassReturnPhase::Aborted;
    CommittedLane = 0.0;
    TargetLane = 0.0;
    ClearSeconds = 0.0;
    PhaseSeconds = 0.0;
    ReturnSeconds = 0.0;
}

RivalPassReturnDecision RivalPassReturnStrategy::Apply(
    PilotCommand route, RivalPassOutput pass,
    const RivalPassReturnSample& sample) noexcept
{
    if (!sample.Simulation)
    {
        Reset();
        return {pass, RivalPassReturnPhase::Legacy};
    }
    const auto& s = sample.Motion;
    if (Gate != s.NextGate)
    {
        Reset();
        Gate = s.NextGate;
    }
    if (!ValidCommand(route) || !ValidCommand(pass.Command))
    {
        Cancel();
        return BrakeAndRetire();
    }
    if (Phase == RivalPassReturnPhase::Aborted ||
        Phase == RivalPassReturnPhase::Completed)
    {
        // Retiring the extension may suppress an optional steer, never a
        // fail-closed legacy brake or arrival decision.
        if (pass.Command.Brake || pass.Command.Arrived)
            return {pass, Phase};
        return {{route, false, 0.0}, Phase};
    }

    const bool extending = Phase == RivalPassReturnPhase::HoldingLane ||
        Phase == RivalPassReturnPhase::Returning;
    if (!ValidMotion(s))
    {
        Cancel();
        return extending ? BrakeAndRetire() :
            RivalPassReturnDecision{pass, Phase};
    }
    if (route.Brake || route.Arrived || pass.Command.Brake || pass.Command.Arrived)
    {
        Cancel();
        return {pass, Phase}; // no override of legacy physical brake or arrival
    }

    if (pass.Passing && !extending)
    {
        // Only an original, measured pass can authorize the later return.
        // There is no path that initiates passing from normal route demand.
        const double lane = pass.TargetLaneOffsetCm;
        if (!std::isfinite(lane) || std::abs(lane) < 300.0 ||
            std::abs(lane) > RivalStraightPassAssist::LaneOffsetCm)
        {
            Phase = RivalPassReturnPhase::Aborted;
            return BrakeAndRetire();
        }
        Phase = RivalPassReturnPhase::ObservingPass;
        CommittedLane = lane;
        TargetLane = lane;
        return {pass, Phase};
    }

    if (!extending && Phase != RivalPassReturnPhase::ObservingPass)
        return {pass, Phase};

    const auto frame = DescribeFleetIncomingStraight(s.NextGate);
    const double along = FleetLaneAlong(frame, s.Rival);
    const double rivalSide = FleetLaneLateral(frame, s.Rival);
    const double playerSide = FleetLaneLateral(frame, s.Player);
    const double rearGap = along - FleetLaneAlong(frame, s.Player);
    const double rivalForward = Project(
        s.RivalVelocityX, s.RivalVelocityY, frame.Forward);
    const double rearClosing = Project(
        s.PlayerVelocityX, s.PlayerVelocityY, frame.Forward) - rivalForward;
    const double relativeLateral = Project(
        s.PlayerVelocityX - s.RivalVelocityX,
        s.PlayerVelocityY - s.RivalVelocityY, frame.Right);
    const double headingDegrees = s.RivalHeadingRadians * 180.0 / std::numbers::pi;
    const bool geometryClear =
        -along >= MinRunwayCm && -along <= frame.LengthCm + 100.0 &&
        rivalForward >= 550.0 && std::abs(rivalSide) <= 500.0 &&
        std::abs(std::remainder(headingDegrees - frame.Heading, 360.0)) <= 28.0 &&
        FleetLanePoseFitsSlab({s.Rival, headingDegrees}, frame.Slab);
    if (!extending)
    {
        if (!geometryClear || !std::isfinite(rearGap) ||
            rearGap < RivalStraightPassAssist::FinishBehindClearanceCm)
        {
            Cancel(); // ended for a different reason, never invent completion
            return {pass, Phase};
        }
        if (std::abs(rivalSide) <= 80.0)
        {
            Cancel();
            Phase = RivalPassReturnPhase::Completed;
            return {pass, Phase};
        }
        if (rivalSide * CommittedLane <= 0.0)
        {
            // The measured body never established the chosen passing
            // side. Do not steer it toward a lane it did not use.
            Cancel();
            return {pass, Phase};
        }
        Phase = RivalPassReturnPhase::HoldingLane;
        // Do not snap outward after the original pass ends. The first
        // hold command retains the measured side within the committed lane.
        TargetLane = std::clamp(rivalSide,
            std::min(0.0, CommittedLane), std::max(0.0, CommittedLane));
    }
    if (!geometryClear || !std::isfinite(rearGap) ||
        !std::isfinite(rearClosing) || !std::isfinite(relativeLateral) ||
        !std::isfinite(playerSide) ||
        PlayerEnteringHold(rearGap, rearClosing, playerSide - TargetLane,
                           relativeLateral))
    {
        Cancel();
        return BrakeAndRetire();
    }

    PhaseSeconds += s.DeltaSeconds;
    const bool rearClear = rearGap >= ClearRearGapCm &&
        rearGap - std::max(0.0, rearClosing) * RearForecastSeconds >= ForecastRearGapCm;
    if (!rearClear)
    {
        // Do not erase progress or jerk outward when the issue is a brief
        // rear-closing pulse; stop shifting now and requalify from there.
        Phase = RivalPassReturnPhase::HoldingLane;
        ClearSeconds = 0.0;
    }
    else if (Phase == RivalPassReturnPhase::HoldingLane)
    {
        ClearSeconds += s.DeltaSeconds;
        if (ClearSeconds >= MinimumClearSeconds - 1.0e-9)
            Phase = RivalPassReturnPhase::Returning;
    }
    if ((Phase == RivalPassReturnPhase::HoldingLane &&
         PhaseSeconds >= MaximumHoldSeconds - 1.0e-9) ||
        PhaseSeconds >= MaximumHoldSeconds + MaximumReturnSeconds - 1.0e-9)
    {
        Cancel();
        return BrakeAndRetire();
    }

    if (Phase == RivalPassReturnPhase::Returning)
    {
        const double step = ReturnRateCmPerSecond * s.DeltaSeconds;
        TargetLane = std::copysign(
            std::max(0.0, std::abs(TargetLane) - step), TargetLane);
        if (std::abs(TargetLane) <= 1.0e-9 && std::abs(rivalSide) <= 80.0)
        {
            Cancel();
            Phase = RivalPassReturnPhase::Completed;
            return {pass, Phase};
        }
        ReturnSeconds += s.DeltaSeconds;
        if (ReturnSeconds >= MaximumReturnSeconds - 1.0e-9)
        {
            Cancel();
            return BrakeAndRetire();
        }
    }

    const double lookAhead = std::clamp(rivalForward * 0.55, 750.0, 1200.0);
    const auto aim = FleetLaneWorld(frame, along + lookAhead, TargetLane);
    if (!FleetLanePoseFitsSlab({aim, frame.Heading}, frame.Slab))
    {
        Cancel();
        return BrakeAndRetire();
    }
    const double targetHeading = std::atan2(aim.Y - s.Rival.Y, aim.X - s.Rival.X);
    const double error = std::remainder(
        targetHeading - s.RivalHeadingRadians, std::numbers::pi * 2.0);
    if (!std::isfinite(error))
    {
        Cancel();
        return BrakeAndRetire();
    }
    auto command = pass.Command;
    command.Steering = std::clamp(
        error / 0.82, -MaximumReturnSteering, MaximumReturnSteering);
    return {{command, true, TargetLane}, Phase};
}
} // namespace latebrake
