#include "Vehicles/SimulationSpeedAuthority.h"

#include "Vehicles/ArcadeReverseSpeedLimit.h"
#include "Vehicles/PlanarSpeedGovernor.h"
#include "Vehicles/ProgressiveRoadLoad.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace latebrake
{
namespace
{
// These are policy bounds for optional speed moderation, not tire/suspension
// constants. Uncertain evidence removes only this supplemental resistance.
constexpr double MinPlanarHeadingLength = 0.98;
constexpr double MaxPlanarHeadingLength = 1.02;
constexpr double EpisodeHeadingCoherence = 0.95; // cos(~18 degrees)
constexpr double VelocityDiscontinuityBase = 150.0;
constexpr double VelocityDiscontinuityPerSecond = 4000.0;
constexpr double AuthorityRiseSeconds = 0.12;
constexpr double OverspeedEpsilonCmPerSecond = 1.0e-6;

bool InRange(double value, double low, double high) noexcept
{
    return std::isfinite(value) && value >= low && value <= high;
}

unsigned QualifiedMask(const ChassisGroundContactSample& validated) noexcept
{
    unsigned mask = 0;
    // The whole contact evaluator already admitted this frame and validated
    // every active hit. Track identities, not just a count, for continuity.
    for (unsigned index = 0; index < validated.Probes.size(); ++index)
    {
        const auto& p = validated.Probes[index];
        if (p.Hit && p.DistanceCm <= ChassisContactMaximumSupportedHeightCm &&
            p.GroundNormalZ >= ChassisContactMinimumGroundNormalZ)
        {
            mask |= 1u << index;
        }
    }
    return mask;
}

struct AuthorityIntegral final
{
    double End = 0.0;
    double Mean = 0.0;
};

AuthorityIntegral MeanRisingAuthority(double prior, double dt) noexcept
{
    // Exact mean of a linear 0->1 admission ramp. Do not round a short
    // final interval up to full force for all of a long physics tick.
    const double timeToFull = (1.0 - prior) * AuthorityRiseSeconds;
    const double riseTime = std::min(timeToFull, dt);
    const double end = std::min(1.0, prior + riseTime / AuthorityRiseSeconds);
    const double mean = (riseTime * (prior + end) * 0.5 +
        (dt - riseTime) * end) / dt;
    return {end, std::clamp(mean, prior, end)};
}
} // namespace

void SimulationSpeedAuthority::Suspend() noexcept
{
    HasEpisode = false;
    Epoch = 0;
    SupportMask = 0;
    Direction = 0;
    PriorSpeed = 0.0;
    PriorAxisX = 0.0;
    PriorAxisY = 0.0;
    EndAuthority = 0.0;
}

SimulationSpeedOutput SimulationSpeedAuthority::Advance(
    const SimulationSpeedSample& s) noexcept
{
    const auto ground = EvaluateChassisGroundContact(s.Contact);
    const double length = std::hypot(s.ForwardX, s.ForwardY);
    const double planar = std::hypot(s.VelocityX, s.VelocityY);
    if (!ground.Valid ||
        !InRange(length, MinPlanarHeadingLength, MaxPlanarHeadingLength) ||
        !InRange(planar, 0.0, PlanarGovernorMaximumSpeedCmPerSecond) ||
        !InRange(s.MassKg, RoadLoadMinimumMassKg, RoadLoadMaximumMassKg) ||
        !InRange(s.ForwardCapCmPerSecond, PlanarGovernorMinimumCapCmPerSecond,
            PlanarGovernorMaximumCapCmPerSecond) ||
        !InRange(s.GripScale, 0.05, 4.0) ||
        !InRange(s.AppliedRightForce, -1.0e8, 1.0e8))
    {
        Suspend();
        return {};
    }

    const double axisX = s.ForwardX / length;
    const double axisY = s.ForwardY / length;
    const double signedSpeed = s.VelocityX * axisX + s.VelocityY * axisY;
    const double lateralSpeed = s.VelocityY * axisX - s.VelocityX * axisY;
    if (s.AppliedRightForce * lateralSpeed > 1.0)
    {
        // The caller's lateral correction must not inject kinetic energy.
        Suspend();
        return {};
    }

    SimulationSpeedOutput out;
    out.Valid = true;
    out.LongitudinalCmPerSecond = signedSpeed;
    const int sign = signedSpeed < 0.0 ? -1 : 1;
    out.DirectionalCapCmPerSecond = sign < 0
        ? MaximumReverseSpeedCmPerSecond(false) : s.ForwardCapCmPerSecond;
    const double excess = std::abs(signedSpeed) - out.DirectionalCapCmPerSecond;
    if (excess <= OverspeedEpsilonCmPerSecond)
    {
        Suspend();
        out.Phase = SimulationSpeedPhase::WithinLimit;
        return out;
    }
    out.ExcessCmPerSecond = excess;

    if (s.OtherLongitudinalBrake)
    {
        Suspend();
        out.Phase = SimulationSpeedPhase::BrakePriority;
        return out;
    }
    if (!ground.HasDriveContact)
    {
        Suspend();
        out.Phase = SimulationSpeedPhase::UnsupportedOverspeed;
        return out;
    }

    // Evaluate the existing soft governor in the chassis-forward basis:
    // projection is (signedSpeed,0), and an already applied body-right
    // acceleration remains orthogonal. Its residual grip equation reduces
    // to sqrt(totalGrip^2 - lateral^2), without deleting actual sideslip.
    const auto candidate = CalculatePlanarSpeedGovernor({
        s.Contact.DeltaSeconds, signedSpeed, 0.0, s.MassKg,
        out.DirectionalCapCmPerSecond, false, ground.ContactTractionScale,
        s.GripScale, 0.0, s.AppliedRightForce, false});
    if (!candidate.Valid)
    {
        Suspend();
        return {};
    }

    const auto mask = QualifiedMask(s.Contact);
    const auto dt = s.Contact.DeltaSeconds;
    const bool coherent = HasEpisode && Epoch == s.ContactEpoch &&
        Direction == sign && std::popcount(mask & SupportMask) >= 2 &&
        axisX * PriorAxisX + axisY * PriorAxisY >= EpisodeHeadingCoherence &&
        std::abs(signedSpeed - PriorSpeed) <=
            VelocityDiscontinuityBase + VelocityDiscontinuityPerSecond * dt;
    const bool nondecreasingSupport = (mask & SupportMask) == SupportMask;
    // A first isolated endpoint never authors an elapsed interval. Losing
    // existing contacts can be tolerated only after baselining current grip;
    // it cannot transfer full authority to another contact set.
    const auto admission = coherent && nondecreasingSupport
        ? MeanRisingAuthority(EndAuthority, dt) : AuthorityIntegral{};

    HasEpisode = true;
    Epoch = s.ContactEpoch;
    SupportMask = mask;
    Direction = sign;
    PriorSpeed = signedSpeed;
    PriorAxisX = axisX;
    PriorAxisY = axisY;
    EndAuthority = admission.End;
    out.ResidualGripLimitedDeceleration = candidate.DecelerationCmPerSecondSquared;
    out.AppliedDeceleration = candidate.DecelerationCmPerSecondSquared * admission.Mean;
    out.ForceX = axisX * candidate.ForceX * admission.Mean;
    out.ForceY = axisY * candidate.ForceX * admission.Mean;
    out.Phase = out.AppliedDeceleration > 0.0
        ? SimulationSpeedPhase::SoftLimiting : SimulationSpeedPhase::ConfirmingOverspeed;
    return out;
}
} // namespace latebrake
