#include "Vehicles/SimulationPitService.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
namespace
{
// These are route/interaction admission tolerances in Unreal centimeters,
// not wheel speed, tire sensor output or an independently measured odometer.
constexpr double ParkMaxSpeedCmPerSecond = 30.0;
constexpr double ParkMaximumExcursionCm = 22.0;
constexpr double ExitMarginCm = 65.0;
constexpr double ExitMinimumDisplacementCm = 55.0;
constexpr double ExitMinimumMotionCmPerSecond = 40.0;
constexpr double ExitMinimumSeconds = 0.18;
constexpr double ChordNoiseCm = 1.5;
constexpr double SpeedJumpFloorCmPerSecond = 75.0;
constexpr double SpeedJumpRateCmPerSecondSquared = 4000.0;
constexpr double ComparisonEpsilon = 1.0e-9;

bool Within(double value, double low, double high) noexcept
{
    return std::isfinite(value) && value >= low && value <= high;
}
} // namespace

void SimulationPitService::Reset() noexcept
{
    ExitRequired = false;
    Suspend();
}

void SimulationPitService::ServiceCommitted() noexcept
{
    // The shared Arcade timer can rearm after a single out-of-bay sample.
    // That must not qualify a new Simulation visit after a preset change.
    ExitRequired = true;
    Suspend();
}

void SimulationPitService::Suspend() noexcept
{
    Begin(Region::None, {}, 0);
}

void SimulationPitService::Begin(Region region,
    const MeasuredPoint& point, std::uint64_t revision) noexcept
{
    LastRegion = region;
    LastRevision = revision;
    Previous = point;
    Anchor = point;
    ExitSeconds = 0.0;
}

SimulationPitAdmission SimulationPitService::Advance(
    const PitServiceObservation& s, const ChassisGroundContactSample& contact,
    std::uint64_t revision, bool armed) noexcept
{
    const auto ground = EvaluateChassisGroundContact(contact);
    if (!s.Authorized || !ground.Valid ||
        !Within(s.DeltaSeconds, ComparisonEpsilon, ChassisContactMaxFrameSeconds) ||
        std::abs(contact.DeltaSeconds - s.DeltaSeconds) > ComparisonEpsilon ||
        !std::isfinite(s.X) || !std::isfinite(s.Y) ||
        !Within(s.PlanarSpeedCmPerSecond, 0.0, 10000.0) ||
        !Within(s.RequestedThrottle, -1.0, 1.0))
    {
        Suspend();
        return {};
    }

    SimulationPitAdmission out;
    out.Valid = true;
    out.VisitAllowed = !ExitRequired;
    armed = armed && out.VisitAllowed;
    bool parked = false;
    bool exiting = false;
    if (HasStablePitGroundSupport(ground, contact.ChassisVerticalSpeedCmPerSecond))
    {
        if (armed)
        {
            // Keeping the existing timer's requirements in this decision
            // ensures that maintenance, pedals or button changes cannot
            // carry a stale stationary anchor into a subsequent hold.
            parked = s.PlanarSpeedCmPerSecond <= ParkMaxSpeedCmPerSecond &&
                DiagnosePitService(s, armed) == PitServiceGuidance::Servicing;
        }
        else if (IsOnPavedSurface({s.X, s.Y}))
        {
            // Leaving the diagnostic painted circle for one frame is not
            // an exit. Admit only fresh, supported travel well past it.
            const double radial = std::hypot(s.X - RacePitBay.X, s.Y - RacePitBay.Y);
            exiting = radial >= RacePitBayRadiusCm + ExitMarginCm &&
                s.PlanarSpeedCmPerSecond >= ExitMinimumMotionCmPerSecond;
        }
    }

    const Region current = parked ? Region::Park : exiting ? Region::Exit : Region::None;
    out.Phase = armed ? SimulationPitPhase::AwaitingPark
                      : SimulationPitPhase::AwaitingPhysicalExit;
    if (current == Region::None)
    {
        Suspend();
        return out;
    }

    const MeasuredPoint point{s.X, s.Y, s.PlanarSpeedCmPerSecond};
    const double dt = s.DeltaSeconds;
    const double distance = std::hypot(point.X - Previous.X, point.Y - Previous.Y);
    const double meanSpeed = 0.5 * (point.Speed + Previous.Speed);
    // This chord/endpoint check rejects a missed teleport/rebase, not a
    // physical acceleration estimate. Valid curves can travel farther than
    // their endpoint chord. We never credit invented distance between gaps.
    const bool continuity = LastRegion == current && LastRevision == revision &&
        std::abs(point.Speed - Previous.Speed) <=
            SpeedJumpFloorCmPerSecond + SpeedJumpRateCmPerSecondSquared * dt &&
        distance <= meanSpeed * dt + ChordNoiseCm;
    if (!continuity)
    {
        Begin(current, point, revision);
        return out;
    }

    const double displacement = std::hypot(point.X - Anchor.X, point.Y - Anchor.Y);
    if (current == Region::Park)
    {
        // Low instantaneous speed is insufficient: a slow crawl must reset
        // the uninterrupted eligible hold once it leaves the parked area.
        // An isolated endpoint neither awards time nor reuses old support.
        if (displacement > ParkMaximumExcursionCm)
        {
            Begin(current, point, revision);
            return out;
        }
        Previous = point;
        out.Phase = SimulationPitPhase::ParkedHold;
        out.ParkedInterval = true;
        return out;
    }

    Previous = point;
    ExitSeconds = std::min(ExitMinimumSeconds, ExitSeconds + dt);
    out.SupportedExitSeconds = ExitSeconds;
    out.ExitDisplacementCm = displacement;
    out.RearmAllowed = ExitSeconds + ComparisonEpsilon >= ExitMinimumSeconds &&
        displacement + ComparisonEpsilon >= ExitMinimumDisplacementCm;
    if (out.RearmAllowed)
    {
        ExitRequired = false;
        out.VisitAllowed = true;
        out.Phase = SimulationPitPhase::ExitConfirmed;
    }
    return out;
}
} // namespace latebrake
