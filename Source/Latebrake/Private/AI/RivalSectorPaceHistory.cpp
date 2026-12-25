#include "AI/RivalSectorPaceHistory.h"

#include "AI/FleetLineAim.h"
#include "AI/RivalRouteProgress.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
constexpr double LongestRaceClockSeconds = 7200.0;
constexpr double MaximumSectorSeconds = 70.0;
constexpr double MinimumSectorSeconds = 0.66;
constexpr double CalibrationStart = 0.13;
constexpr double CalibrationEnd = 0.91;
constexpr double MaximumInteriorStride = 0.105;
constexpr double MaximumInteriorReverse = 0.012;
constexpr double MaximumPoseResidualCm = 95.0;
constexpr double MaximumHeadingError = 29.0;
constexpr double MaximumLateralSpeed = 580.0;
constexpr double MinimumInteriorSpeed = 240.0;
constexpr double MaximumObservedSpeed = 9000.0;
constexpr double MaximumDurationRatio = 1.20;
constexpr double MaximumPaceRatio = 1.28;
constexpr unsigned ProfileMaximumVisitGap = 3;

bool ValidClock(double t) noexcept
{
    return std::isfinite(t) && t >= 0.0 && t <= LongestRaceClockSeconds;
}

double Dot(CircuitPoint p, CircuitPoint axis) noexcept
{
    return p.X * axis.X + p.Y * axis.Y;
}

bool Consistent(double a, double b, double ratio) noexcept
{
    const double low = std::min(a, b);
    return low > 0.0 && std::max(a, b) <= low * ratio;
}

bool MotionMatches(CircuitPoint oldPose, CircuitPoint current, CircuitPoint oldVelocity,
    CircuitPoint velocity, double dt) noexcept
{
    return std::hypot(current.X - oldPose.X - 0.5 * (oldVelocity.X + velocity.X) * dt,
                      current.Y - oldPose.Y - 0.5 * (oldVelocity.Y + velocity.Y) * dt)
        <= MaximumPoseResidualCm;
}
} // namespace

RivalSectorMotion ReadRivalSectorMotion(const RivalSectorPaceFrame& s) noexcept
{
    if (!IsCircuitGate(s.NextGate) || !s.Frame || !ValidClock(s.LiveClock) ||
        !RivalRouteProgress::HasQualifiedFrameTime(s.FrameSeconds) ||
        !IsValidStartGridPose(s.Actual) ||
        !(std::hypot(s.Velocity.X, s.Velocity.Y) <= MaximumObservedSpeed))
        return {};

    const auto road = DescribeFleetIncomingStraight(s.NextGate);
    const int prior = (s.NextGate + CircuitGateCount - 1) % CircuitGateCount;
    const auto previous = CircuitGate(prior);
    const auto authoredLength = std::hypot(road.Gate.X - previous.X, road.Gate.Y - previous.Y);
    if (road.Slab < 0 || road.LengthCm < 3200.0 || road.LengthCm > 6200.0 ||
        std::abs(authoredLength - road.LengthCm) > 1.0 ||
        std::abs(FleetLaneAlong(road, previous) + road.LengthCm) > 1.0)
        return {};

    const double phase = 1.0 + FleetLaneAlong(road, s.Actual.Position) / road.LengthCm;
    const double forward = Dot(s.Velocity, road.Forward);
    // The real turn around the prior/next gate can temporarily be on the
    // adjoining slab. Never sample those deadbands as straight-line pace.
    if (phase < CalibrationStart || phase > CalibrationEnd)
        return {phase >= -0.22 && phase <= 1.20, false, phase, road.LengthCm, forward};

    const bool cleanGeometry = s.QualifiedRoadContact &&
        FleetLanePoseFitsSlab(s.Actual, road.Slab) &&
        std::abs(std::remainder(s.Actual.HeadingDegrees - road.Heading, 360.0)) <=
            MaximumHeadingError && std::abs(Dot(s.Velocity, road.Right)) <= MaximumLateralSpeed &&
        forward >= MinimumInteriorSpeed;
    return {cleanGeometry, true, phase, road.LengthCm, forward};
}

void RivalSectorPaceHistory::Reset() noexcept
{
    CurrentEpoch = {};
    HasEpoch = false;
    Pending = {};
    History = {};
}

void RivalSectorPaceHistory::MatchEpoch(RivalSectorPaceEpoch epoch) noexcept
{
    if (HasEpoch && epoch == CurrentEpoch) return;
    Reset();
    HasEpoch = true;
    CurrentEpoch = epoch;
}

void RivalSectorPaceHistory::CloseSector(const RivalVerifiedSectorBoundary& boundary) noexcept
{
    auto& known = History[static_cast<unsigned>(boundary.ClosedGate)];
    ++known.Visits;
    const double seconds = boundary.LiveClock - Pending.BoundaryClock;
    if (Pending.Tainted || Pending.Assisted || Pending.Landmarks != RivalSectorLandmarks.size() ||
        Pending.LastFrame >= boundary.Frame || boundary.Frame - Pending.LastFrame > 1 ||
        !(seconds >= MinimumSectorSeconds && seconds <= MaximumSectorSeconds) ||
        boundary.LiveClock < Pending.LastClock || boundary.LiveClock - Pending.LastClock > 0.18)
        return;

    // A positive profile is evidence of a controlled comparable traversal,
    // not the fastest or most recently driven race result.
    known.Previous = known.Latest;
    known.Latest = {Pending.Pace, seconds, known.Visits};
}

void RivalSectorPaceHistory::OnVerifiedBoundary(const RivalVerifiedSectorBoundary& boundary) noexcept
{
    if (!boundary.Simulation)
    {
        Reset();
        return;
    }
    MatchEpoch(boundary.Epoch);
    if (!IsCircuitGate(boundary.ClosedGate) ||
        boundary.VerifiedSuccessor != (boundary.ClosedGate + 1) % CircuitGateCount ||
        !boundary.Frame || !ValidClock(boundary.LiveClock) ||
        (Pending.BoundaryFrame && boundary.Frame <= Pending.BoundaryFrame))
    {
        // Do not let duplicate or out-of-order boundaries re-open a visit.
        if (Pending.Sector >= 0) Pending.Tainted = true;
        return;
    }
    if (Pending.Sector == boundary.ClosedGate)
        CloseSector(boundary);
    else if (Pending.Sector >= 0)
    {
        // An unexpected but valid adjudicator boundary closes no telemetry.
        // Leave unrelated completed sector histories untouched.
        ++History[static_cast<unsigned>(Pending.Sector)].Visits;
    }
    Pending = {};
    Pending.Sector = boundary.VerifiedSuccessor;
    Pending.BoundaryFrame = Pending.LastFrame = boundary.Frame;
    Pending.BoundaryClock = Pending.LastClock = boundary.LiveClock;
}

RivalSectorMotion RivalSectorPaceHistory::Observe(const RivalSectorPaceFrame& s) noexcept
{
    if (!s.Simulation)
    {
        Reset();
        return {};
    }
    MatchEpoch(s.Epoch);
    const auto motion = ReadRivalSectorMotion(s);
    if (Pending.Sector != s.NextGate || !s.Frame || s.Frame == Pending.BoundaryFrame)
        return {};

    if (s.Frame <= Pending.LastFrame)
    {
        Pending.Tainted = true;
        return {};
    }
    const bool consecutive = s.Frame - Pending.LastFrame == 1;
    const double observedClockDelta = s.LiveClock - Pending.LastClock;
    Pending.LastFrame = s.Frame;
    Pending.LastClock = s.LiveClock;
    if (!consecutive || !motion.Available || s.Busy ||
        !(observedClockDelta > 0.0 && observedClockDelta <= s.FrameSeconds * 1.85 + 1.0e-6))
    {
        Pending.Tainted = true;
        Pending.MotionBaseline = false;
        return motion;
    }
    // In addition to one-frame checks, a gradual wrong-way excursion
    // cannot be disguised as many small legal planar samples.
    const double maxDrop = motion.Interior ? 0.018 : 0.055;
    if (Pending.HasMeasuredProgress && Pending.HighPhase - motion.Phase > maxDrop)
        Pending.Tainted = true;
    Pending.HighPhase = Pending.HasMeasuredProgress
        ? std::max(Pending.HighPhase, motion.Phase) : motion.Phase;
    Pending.HasMeasuredProgress = true;
    if (!motion.Interior)
    {
        Pending.MotionBaseline = false;
        return motion;
    }

    const double stride = motion.Phase - Pending.LastPhase;
    if (Pending.MotionBaseline &&
        (stride < -MaximumInteriorReverse || stride > MaximumInteriorStride ||
         !MotionMatches(Pending.LastPose, s.Actual.Position, Pending.LastVelocity,
                       s.Velocity, s.FrameSeconds)))
        Pending.Tainted = true;

    if (!Pending.Tainted && Pending.Landmarks < RivalSectorLandmarks.size())
    {
        const double sought = RivalSectorLandmarks[Pending.Landmarks];
        // A missing first landmark or a hole across two intended
        // landmarks cannot be filled with guessed sector-average speed.
        if (!Pending.MotionBaseline && motion.Phase > sought)
            Pending.Tainted = true;
        else if (Pending.MotionBaseline && Pending.LastPhase <= sought &&
                 sought <= motion.Phase && stride > 0.0)
        {
            const double fraction = (sought - Pending.LastPhase) / stride;
            Pending.Pace[Pending.Landmarks] =
                std::lerp(Pending.LastForward, motion.ForwardCmS, fraction);
            ++Pending.Landmarks;
        }
    }
    Pending.LastPhase = motion.Phase;
    Pending.LastForward = motion.ForwardCmS;
    Pending.LastPose = s.Actual.Position;
    Pending.LastVelocity = s.Velocity;
    Pending.MotionBaseline = true;
    return motion;
}

void RivalSectorPaceHistory::ExcludeAssistedVisit() noexcept
{
    if (Pending.Sector >= 0) Pending.Assisted = true;
}

bool RivalSectorPaceHistory::EligibleCurrentVisit(int sector) const noexcept
{
    return IsCircuitGate(sector) && Pending.Sector == sector && Pending.MotionBaseline &&
        !Pending.Tainted;
}

RivalSectorPaceProfile RivalSectorPaceHistory::Profile(int sector) const noexcept
{
    if (!IsCircuitGate(sector)) return {};
    const auto& known = History[static_cast<unsigned>(sector)];
    RivalSectorPaceProfile result{};
    result.Sector = sector;
    result.CleanVisits = (known.Latest.Ordinal ? 1U : 0U) + (known.Previous.Ordinal ? 1U : 0U);
    if (result.CleanVisits < 2 ||
        known.Visits - known.Previous.Ordinal > ProfileMaximumVisitGap ||
        !Consistent(known.Latest.Seconds, known.Previous.Seconds, MaximumDurationRatio))
        return result;

    for (unsigned i = 0; i < RivalSectorLandmarks.size(); ++i)
    {
        if (!Consistent(known.Latest.Pace[i], known.Previous.Pace[i], MaximumPaceRatio))
            return result;
        result.PaceCmS[i] = std::min(known.Latest.Pace[i], known.Previous.Pace[i]);
    }
    result.MeanSectorSeconds = 0.5 * (known.Latest.Seconds + known.Previous.Seconds);
    result.Ready = true;
    return result;
}
} // namespace latebrake
