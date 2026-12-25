#include "AI/RivalBendLineStrategy.h"
#include "AI/FleetLineAim.h"
#include "AI/RivalRouteProgress.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace latebrake
{
void RivalBendLineStrategy::Reset() noexcept
{
    Gate = -1;
    HasActive = false;
    ClearPending();
}

BendLineAim RivalBendLineStrategy::Update(const BendLineSample& s) noexcept
{
    const auto fallback = RivalGateRunThroughPoint(s.NextGate);
    if (!s.Simulation)
    {
        Reset();
        return {fallback, BendLine::Center, BendAimStatus::LegacyMode, 0};
    }
    if (!IsCircuitGate(s.NextGate) || !s.PhysicsReady || !s.PlayerReady ||
        !RivalRouteProgress::HasQualifiedFrameTime(s.FrameSeconds) ||
        !ValidVelocity(s.RivalVelocity) || !ValidVelocity(s.PlayerVelocity) ||
        !std::isfinite(s.Player.X) || !std::isfinite(s.Player.Y))
    {
        Reset();
        return {fallback, BendLine::Center, BendAimStatus::InvalidObservation, 0};
    }
    if (Gate != s.NextGate)
    {
        Reset();
        Gate = s.NextGate;
    }

    const auto route = DescribeFleetIncomingStraight(s.NextGate);
    const double along = FleetLaneAlong(route, s.Rival.Position);
    const double lateral = FleetLaneLateral(route, s.Rival.Position);
    const double headingError = std::remainder(
        s.Rival.HeadingDegrees - route.Heading, 360.0);
    const double forwardSpeed = Dot(s.RivalVelocity, route.Forward);
    // Aid the final approach and established outgoing straight only.
    // A chassis still in the slab junction, heading into the bend, is
    // intentionally left to the legacy turn and corner-brake system.
    const bool nearEntry = along >= -2400.0 && along <= -150.0;
    const bool nearExit = along + route.LengthCm >= 260.0 &&
        along + route.LengthCm <= 1450.0;
    if ((!nearEntry && !nearExit) || !std::isfinite(headingError) ||
        std::abs(headingError) > 28.0 || forwardSpeed < 500.0 ||
        std::abs(lateral) > GateLateralHalfWidthCm ||
        !FleetLanePoseFitsSlab(s.Rival, route.Slab))
    {
        LoseGuidance();
        return {fallback, BendLine::Center, BendAimStatus::OutsideSupportedGeometry, 0};
    }

    const auto next = CircuitGate((s.NextGate + 1) % CircuitGateCount);
    const CircuitPoint outbound{next.X - route.Gate.X, next.Y - route.Gate.Y};
    const double turn = route.Forward.X * outbound.Y - route.Forward.Y * outbound.X;
    if (std::abs(turn) < 1.0)
    {
        LoseGuidance();
        return {fallback, BendLine::Center, BendAimStatus::OutsideSupportedGeometry, 0};
    }

    const double targetAlong = std::min(350.0, along +
        std::clamp(forwardSpeed * 0.55, 800.0, 1450.0));
    const double lookAhead = targetAlong - along;
    const double horizon = std::clamp(lookAhead / forwardSpeed, 0.30, 1.0);
    const double taper = std::clamp(-targetAlong / 1000.0, 0.0, 1.0);
    const double bias = NearGateBiasCm + (OpenBiasCm - NearGateBiasCm) * taper;
    const double insideSign = std::copysign(1.0, turn);
    struct Candidate final
    {
        CircuitPoint Target{};
        double Score = 0.0;
        bool Usable = false;
    };

    const std::array<BendLine, 3> lines{
        BendLine::Center, BendLine::Inside, BendLine::Outside};
    std::array<Candidate, 3> options{};
    unsigned count = 0;
    int best = -1;
    for (unsigned i = 0; i != lines.size(); ++i)
    {
        const BendLine line = lines[i];
        const double preferred = line == BendLine::Center ? 0.0 :
            bias * insideSign * (line == BendLine::Inside ? 1.0 : -1.0);
        const double targetSide = std::clamp(preferred,
            lateral - MaxSideStepCm, lateral + MaxSideStepCm);
        const auto target = FleetLaneWorld(route, targetAlong, targetSide);
        if (std::abs(targetSide) > GateLateralHalfWidthCm - 40.0 ||
            !FleetLanePoseFitsSlab({target, route.Heading}, route.Slab) ||
            ProjectedConflict(s, route, along, lateral, lookAhead,
                targetSide - lateral, horizon))
        {
            continue;
        }
        // Geometry first, then minimum lateral change. Center is the
        // neutral tie-break; a latched safe line earns a small switch cost.
        const double score = std::abs(targetSide - lateral) +
            (line == BendLine::Center ? 0.0 : 22.0) -
            (HasActive && line == Active ? 42.0 : 0.0);
        options[i] = {target, score, true};
        ++count;
        if (best < 0 || score < options[static_cast<unsigned>(best)].Score)
            best = static_cast<int>(i);
    }

    if (best < 0)
    {
        LoseGuidance();
        return {fallback, BendLine::Center, BendAimStatus::NoClearCandidate, 0};
    }

    const auto desired = lines[static_cast<unsigned>(best)];
    if (HasActive && !options[static_cast<unsigned>(Active)].Usable)
        LoseGuidance(); // do not hold any newly blocked strategy line
    if (!HasActive || desired != Active)
    {
        if (!HasPending || desired != Pending)
        {
            Pending = desired;
            HasPending = true;
            PendingSeconds = 0.0;
        }
        else PendingSeconds += s.FrameSeconds;
        if (PendingSeconds >= PreferenceHoldSeconds - 1.0e-9)
        {
            Active = desired;
            HasActive = true;
            ClearPending();
        }
    }
    else
    {
        ClearPending();
    }
    if (!HasActive)
        return {fallback, BendLine::Center, BendAimStatus::Stabilizing, count};

    return {options[static_cast<unsigned>(Active)].Target, Active,
        BendAimStatus::Guidance, count};
}

double RivalBendLineStrategy::Dot(CircuitPoint a, CircuitPoint b) noexcept
{
    return a.X * b.X + a.Y * b.Y;
}

bool RivalBendLineStrategy::ValidVelocity(CircuitPoint v) noexcept
{
    return std::isfinite(v.X) && std::isfinite(v.Y) &&
        std::hypot(v.X, v.Y) <= 15000.0;
}

bool RivalBendLineStrategy::ProjectedConflict(const BendLineSample& s,
    const FleetIncomingStraight& route, double along, double side,
    double span, double sideDelta, double horizon) noexcept
{
    // Quantify the swept overlap, not a single time sample. For both
    // axes, the assumed candidate center runs linearly to its target
    // while the observed player motion is held constant over the short
    // horizon. These margins are conservative screens, not contact.
    constexpr double LongitudinalClearanceCm = 760.0;
    constexpr double LateralClearanceCm = 420.0;
    const double x = FleetLaneAlong(route, s.Player) - along;
    const double y = FleetLaneLateral(route, s.Player) - side;
    const double dx = Dot(s.PlayerVelocity, route.Forward) * horizon - span;
    const double dy = Dot(s.PlayerVelocity, route.Right) * horizon - sideDelta;
    if (!std::isfinite(x) || !std::isfinite(y) ||
        !std::isfinite(dx) || !std::isfinite(dy))
        return true;
    double start = 0.0, end = 1.0;
    return ClipWindow(x, dx, LongitudinalClearanceCm, start, end) &&
        ClipWindow(y, dy, LateralClearanceCm, start, end);
}

bool RivalBendLineStrategy::ClipWindow(double origin, double change, double bound,
                       double& start, double& end) noexcept
{
    if (change == 0.0) return std::abs(origin) <= bound;
    const double a = (-bound - origin) / change;
    const double b = (bound - origin) / change;
    start = std::max(start, std::min(a, b));
    end = std::min(end, std::max(a, b));
    return start <= end;
}

void RivalBendLineStrategy::LoseGuidance() noexcept
{
    HasActive = false;
    ClearPending();
}

void RivalBendLineStrategy::ClearPending() noexcept
{
    HasPending = false;
    PendingSeconds = 0.0;
}

} // namespace latebrake
