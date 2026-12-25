#include "AI/RivalPitBerthEvidence.h"

#include "AI/FleetLineAim.h"
#include "AI/RivalRouteProgress.h"
#include "Racing/RacePitService.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
using Phase = PitBerthPhase;
constexpr double InnerBerthMarginCm = 50.0;
constexpr double IngressDistanceCm = 1650.0;
constexpr double BerthReleaseDistanceCm = 430.0;
constexpr double EnterProjectionSeconds = 1.02;
constexpr double MaximumRivalSpeedCmS = 4700.0;
constexpr double MaximumInboundSpeedCmS = 2400.0;
constexpr double MaximumParkedSpeedCmS = 225.0;
constexpr double MinimumSideToBayCmS = 95.0;
constexpr double MinimumApproachProjectionCmS = 165.0;
constexpr double PairMotionToleranceCm = 90.0;

double Dot(CircuitPoint a, CircuitPoint b) noexcept
{
    return a.X * b.X + a.Y * b.Y;
}

CircuitPoint Delta(CircuitPoint a, CircuitPoint b) noexcept
{
    return {a.X - b.X, a.Y - b.Y};
}

bool Coherent(CircuitPoint prior, CircuitPoint current, CircuitPoint oldVelocity,
              CircuitPoint velocity, double dt) noexcept
{
    const auto travel = Delta(current, prior);
    return std::hypot(travel.X - 0.5 * (velocity.X + oldVelocity.X) * dt,
        travel.Y - 0.5 * (velocity.Y + oldVelocity.Y) * dt) <= PairMotionToleranceCm;
}

bool ValidRide(const FleetIncomingStraight& road, CircuitPose pose,
               CircuitPoint velocity, double speed) noexcept
{
    return std::hypot(velocity.X, velocity.Y) <= speed &&
        FleetLanePoseFitsSlab(pose, road.Slab);
}

bool TrueIncomingPath(CircuitPoint fromBay, CircuitPoint velocity) noexcept
{
    const double distance = std::hypot(fromBay.X, fromBay.Y);
    if (distance <= RacePitBayRadiusCm || distance > IngressDistanceCm)
        return false;

    // Intersect the actual authored bay's inner circle with the observed
    // straight-line motion. A tangent/outgoing/contact-strip crossing is
    // not read as a pit choice simply because of lateral velocity.
    const double speedSquared = Dot(velocity, velocity);
    const double toward = -Dot(fromBay, velocity);
    if (speedSquared <= 1.0 || toward / distance < MinimumApproachProjectionCmS)
        return false;
    const double berth = RacePitBayRadiusCm - InnerBerthMarginCm;
    const double determinant = toward * toward -
        speedSquared * (distance * distance - berth * berth);
    if (!std::isfinite(determinant) || determinant <= 0.0)
        return false;
    const double entrySeconds = (toward - std::sqrt(determinant)) / speedSquared;
    return entrySeconds >= 0.0 && entrySeconds <= EnterProjectionSeconds;
}
} // namespace

void RivalPitBerthEvidence::Drop() noexcept
{
    State = PitBerthPhase::Clear;
    IngressSeconds = ParkSeconds = ClearSeconds = 0.0;
    HasPrior = false;
}

void RivalPitBerthEvidence::Reset() noexcept
{
    Prior = {};
    Drop();
}

RivalPitBerthObservation RivalPitBerthEvidence::Observe(const RivalPitBerthFrame& s) noexcept
{
    const auto& motion = s.Motion;
    if (!motion.Simulation)
    {
        Reset();
        return {Phase::Legacy};
    }
    if (!s.WorldFrame || s.WorldFrame <= Prior.WorldFrame)
    {
        Drop();
        return {};
    }
    const bool fresh = HasPrior && s.WorldFrame - Prior.WorldFrame == 1 &&
        s.RivalPlacement == Prior.RivalPlacement && s.PlayerPlacement == Prior.PlayerPlacement &&
        motion.ActorKey == Prior.Motion.ActorKey && motion.NextGate == Prior.Motion.NextGate &&
        Coherent(Prior.Motion.Rival.Position, motion.Rival.Position,
            Prior.Motion.RivalVelocity, motion.RivalVelocity, motion.FrameSeconds) &&
        Coherent(Prior.Motion.Leader.Position, motion.Leader.Position,
            Prior.Motion.LeaderVelocity, motion.LeaderVelocity, motion.FrameSeconds);
    Prior = s;

    const auto road = DescribeFleetIncomingStraight(motion.NextGate);
    const double bayAlong = FleetLaneAlong(road, RacePitBay);
    const double baySide = FleetLaneLateral(road, RacePitBay);
    if (!s.MeasuredPavedPair || !motion.Qualified || !motion.ActorKey ||
        !RivalRouteProgress::HasQualifiedFrameTime(motion.FrameSeconds) ||
        !IsCircuitGate(motion.NextGate) || bayAlong >= 0.0 || bayAlong <= -road.LengthCm ||
        std::abs(baySide) <= RacePitBayRadiusCm ||
        !FleetLanePoseFitsSlab({RacePitBay, road.Heading}, road.Slab) ||
        !ValidRide(road, motion.Rival, motion.RivalVelocity, MaximumRivalSpeedCmS) ||
        !ValidRide(road, motion.Leader, motion.LeaderVelocity, MaximumInboundSpeedCmS) ||
        std::abs(std::remainder(motion.Rival.HeadingDegrees - road.Heading, 360.0)) > 28.0)
    {
        Drop();
        return {};
    }

    if (!fresh)
        Drop();
    HasPrior = true;
    const double rivalAlong = FleetLaneAlong(road, motion.Rival.Position);
    const double rivalPace = Dot(motion.RivalVelocity, road.Forward);
    const auto report = [&](PitBerthPhase phase) {
        return RivalPitBerthObservation{phase, bayAlong, baySide, rivalAlong, rivalPace};
    };
    if (!fresh)
        return report(Phase::ObservingIngress);

    const auto fromBay = Delta(motion.Leader.Position, RacePitBay);
    const double towardSide = -std::copysign(1.0, Dot(fromBay, road.Right)) *
        Dot(motion.LeaderVelocity, road.Right);
    const double dt = motion.FrameSeconds;
    const bool parked = IsInRacePitBay(motion.Leader.Position.X, motion.Leader.Position.Y) &&
        std::hypot(motion.LeaderVelocity.X, motion.LeaderVelocity.Y) <= MaximumParkedSpeedCmS;
    const bool entering = towardSide >= MinimumSideToBayCmS &&
        Dot(motion.LeaderVelocity, road.Forward) >= -75.0 &&
        std::abs(std::remainder(motion.Leader.HeadingDegrees - road.Heading, 360.0)) <= 58.0 &&
        TrueIncomingPath(fromBay, motion.LeaderVelocity);

    const bool wasReserved = report(State).ReservesBerth();
    if (parked)
    {
        IngressSeconds = ClearSeconds = 0.0;
        ParkSeconds = std::min(MinimumParkSeconds, ParkSeconds + dt);
        State = ParkSeconds >= MinimumParkSeconds || wasReserved ? Phase::Parked : Phase::ObservingIngress;
    }
    else if (entering)
    {
        ClearSeconds = ParkSeconds = 0.0;
        IngressSeconds = std::min(MinimumIngressSeconds, IngressSeconds + dt);
        State = IngressSeconds >= MinimumIngressSeconds || wasReserved ? Phase::Incoming : Phase::ObservingIngress;
    }
    else
    {
        IngressSeconds = ParkSeconds = 0.0;
        if (!wasReserved)
            State = Phase::Clear;
        else
        {
            const double distance = std::hypot(fromBay.X, fromBay.Y);
            // The old egress aid owns acceleration into the race lane.
            // This only stops reserving the bay once the real footprint
            // moved sufficiently away over a contiguous observation.
            if (distance >= BerthReleaseDistanceCm &&
                Dot(fromBay, motion.LeaderVelocity) >= -10.0)
                ClearSeconds = std::min(MeasuredClearSeconds, ClearSeconds + dt);
            else
                ClearSeconds = 0.0;
            State = ClearSeconds >= MeasuredClearSeconds ? Phase::Clear : Phase::Clearing;
        }
    }
    return report(State);
}
} // namespace latebrake
