#include "Vehicles/SimulationSurfaceResponse.h"

#include "Track/CircuitLayout.h"
#include "Vehicles/ProgressiveRoadLoad.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace latebrake
{
namespace
{
constexpr double MaximumSurfaceCoordinate = 25000.0;
constexpr double MaximumSurfaceSpeedCmPerSecond = 15000.0;
constexpr double MaximumSurfaceYawRadiansPerSecond = 40.0;
// Real FL/FR/RL/RR probe offsets are 122×68 cm. Bound the planar
// lever arm with margin for the locked-pitch/roll chassis; not a tire radius.
constexpr double MaxProbeArmCm = 165.0;
constexpr double ContactPointNoiseCm = 4.0;
constexpr double StationaryChassisSpeedCmPerSecond = 1.0;
constexpr double StationaryChassisYawRadiansPerSecond = 0.01;
constexpr double MinimumTravelCm = 1.0e-7;
constexpr double ShoulderBlendWidthCm = 90.0;
constexpr double PickupBuildDistanceCm = 260.0;
constexpr double PickupCleanDistanceCm = 1300.0;
constexpr double PickupContinuityLimitSeconds = 0.18;
constexpr double MaximumTrackedGapSeconds = 1.0;
constexpr double DirectGripLoss = 0.25;
constexpr double PickupGripLoss = 0.12;
constexpr double DirectMotorLoss = 0.14;
constexpr double PickupMotorLoss = 0.11;
constexpr double DirectRollingIncrease = 0.38;
constexpr double PickupRollingIncrease = 0.07;

struct SurfaceMeasurement final
{
    bool Valid = false;
    bool HasDriveContact = false;
    int QualifiedCount = 0;
    double ContactScale = 0.0;
    std::array<bool, 4> Qualified{};
    std::array<double, 4> DistancePastPavement{};
};

double DistanceOutsideAuthoredRoad(double x, double y) noexcept
{
    // Existing track geometry is the classifier; no fabricated material
    // property is obtained from the traces. Shortest distance to the
    // union of actual starter asphalt slabs also respects their overlaps.
    if (IsOnPavedSurface({x, y}))
        return 0.0;

    double nearest = std::numeric_limits<double>::infinity();
    for (const auto& slab : StarterRoadSlabs)
    {
        const double dx = std::max(0.0, std::abs(x - slab.Center.X) - slab.HalfX);
        const double dy = std::max(0.0, std::abs(y - slab.Center.Y) - slab.HalfY);
        nearest = std::min(nearest, dx * dx + dy * dy);
    }
    return std::sqrt(nearest);
}

bool ValidSurfacePoint(const SimulationSurfacePoint& point) noexcept
{
    return point.Available && std::isfinite(point.X) && std::isfinite(point.Y) &&
        std::abs(point.X) <= MaximumSurfaceCoordinate &&
        std::abs(point.Y) <= MaximumSurfaceCoordinate;
}

SurfaceMeasurement Measure(const SimulationSurfaceFrame& input) noexcept
{
    if (!std::isfinite(input.PlanarSpeedCmPerSecond) ||
        input.PlanarSpeedCmPerSecond < 0.0 ||
        input.PlanarSpeedCmPerSecond > MaximumSurfaceSpeedCmPerSecond)
        return {};

    const auto ground = EvaluateChassisGroundContact(input.Ground);
    if (!ground.Valid)
        return {};
    SurfaceMeasurement measured;
    measured.HasDriveContact = ground.HasDriveContact;
    measured.ContactScale = ground.ContactTractionScale;
    for (unsigned i = 0; i < input.Ground.Probes.size(); ++i)
    {
        if (!input.Ground.Probes[i].Hit)
            continue;
        // Apply the current shared contact validator to a one-probe
        // projection; duplicating its normal/height thresholds could admit
        // a corner the actual vehicle does not let support driving.
        ChassisGroundContactSample single = input.Ground;
        single.Probes = {};
        single.Probes[i] = input.Ground.Probes[i];
        const auto admitted = EvaluateChassisGroundContact(single);
        if (!admitted.Valid)
            return {};
        if (admitted.SupportingProbes != 1)
            continue;
        if (!ValidSurfacePoint(input.Points[i]))
            return {};

        measured.Qualified[i] = true;
        ++measured.QualifiedCount;
        const auto& point = input.Points[i];
        measured.DistancePastPavement[i] = DistanceOutsideAuthoredRoad(point.X, point.Y);
        if (!std::isfinite(measured.DistancePastPavement[i]))
            return {};
    }
    if (measured.QualifiedCount != ground.SupportingProbes)
        return {};

    measured.Valid = true;
    return measured;
}

double ShoulderExposure(double distance) noexcept
{
    const double x = std::clamp(distance / ShoulderBlendWidthCm, 0.0, 1.0);
    return x * x * (3.0 - 2.0 * x);
}

struct PickupResponse final
{
    double Mean = 0.0;
    double End = 0.0;
};

struct TravelResult final
{
    SurfaceTravelEvidence Evidence = SurfaceTravelEvidence::Unavailable;
    double Distance = 0.0;
};

TravelResult AdmitTravel(const SimulationSurfacePoint& point,
    double previousX, double previousY, double priorSpeed, double priorYaw,
    const SimulationSurfaceFrame& frame) noexcept
{
    // Only consecutive qualified endpoints can certify observed planar
    // patch travel. Chassis speed and yaw are upper bounds, never distance
    // sources. In a turn, actual inner/outer probe chords may differ.
    const double distance = std::hypot(point.X - previousX, point.Y - previousY);
    const double maxSpeed = std::max(priorSpeed, frame.PlanarSpeedCmPerSecond);
    const double maxYaw = std::max(std::abs(priorYaw), std::abs(frame.YawRadiansPerSecond));
    const bool still = maxSpeed <= StationaryChassisSpeedCmPerSecond &&
        maxYaw <= StationaryChassisYawRadiansPerSecond;
    const double envelope = ContactPointNoiseCm + (still ? 0.0 :
        (maxSpeed + MaxProbeArmCm * maxYaw) * frame.Ground.DeltaSeconds);
    if (distance > envelope)
        return {SurfaceTravelEvidence::Discontinuity, 0.0};
    if (still || distance <= MinimumTravelCm)
        return {SurfaceTravelEvidence::Stationary, 0.0};
    return {SurfaceTravelEvidence::Measured, distance};
}

PickupResponse LinearExposureStep(double prior, double first, double last,
    double distance, double scale) noexcept
{
    if (distance <= MinimumTravelCm)
        return {prior, prior};

    // Solve d(pickup)/d(distance)=(exposure-pickup)/scale with a linear
    // exposure reconstruction between measured endpoints. Use the exact
    // distance mean for same-frame grip, not only the endpoint state.
    const double x = distance / scale;
    const double rise = -std::expm1(-x);
    double rampEnd;
    double rampMean;
    if (x < .001)
    {
        rampEnd = x * (.5 - x * (1.0 / 6.0 - x * (1.0 / 24.0 -
            x * (1.0 / 120.0 - x / 720.0))));
        rampMean = x * (1.0 / 6.0 - x * (1.0 / 24.0 -
            x * (1.0 / 120.0 - x / 720.0)));
    }
    else
    {
        rampEnd = 1.0 - rise / x;
        rampMean = .5 - rampEnd / x;
    }
    const double gap = first - prior;
    const double change = last - first;
    const double lo = std::min({prior, first, last});
    const double hi = std::max({prior, first, last});
    return {std::clamp(prior + gap * rampEnd + change * rampMean, lo, hi),
        std::clamp(prior + gap * rise + change * rampEnd, lo, hi)};
}

PickupResponse AdvancePickup(double prior, double first, double last,
    double distance) noexcept
{
    if (distance <= MinimumTravelCm)
        return {prior, prior};

    const double balance = first - prior;
    const double change = last - first;
    const bool buildingAtStart = balance > 0.0 || (balance == 0.0 && change > 0.0);
    const double initialScale = buildingAtStart ? PickupBuildDistanceCm : PickupCleanDistanceCm;
    const bool mayCross = (balance < 0.0 && change > 0.0) ||
        (balance > 0.0 && change < 0.0);
    if (!mayCross)
        return LinearExposureStep(prior, first, last, distance, initialScale);

    // Under a linear gate the exposure-minus-pickup error can cross zero
    // once. Solve that point and switch between the existing build/clean
    // rates there; splitting a linear segment elsewhere gives the same
    // endpoint and weighted mean within floating-point rounding.
    const double ratio = (std::abs(balance) / std::abs(change)) * (distance / initialScale);
    const double crossing = initialScale * std::log1p(ratio);
    if (!(crossing < distance))
        return LinearExposureStep(prior, first, last, distance, initialScale);

    const double fraction = crossing / distance;
    const double switchExposure = std::lerp(first, last, fraction);
    const auto before = LinearExposureStep(prior, first, switchExposure, crossing, initialScale);
    const double finalScale = buildingAtStart ? PickupCleanDistanceCm : PickupBuildDistanceCm;
    const auto after = LinearExposureStep(switchExposure, switchExposure, last,
        distance - crossing, finalScale);
    return {std::lerp(after.Mean, before.Mean, fraction), after.End};
}

struct FootprintAggregate final
{
    int Count = 0;
    double GripSum = 0.0;
    double ShoulderSum = 0.0;
    double PickupSum = 0.0;

    void Observe(double grip, double exposure, double pickup) noexcept
    {
        ++Count;
        GripSum += grip;
        ShoulderSum += exposure;
        PickupSum += pickup;
    }
};

double MeanAxleGrip(const FootprintAggregate& axle, double baseline) noexcept
{
    return axle.Count > 0 ? axle.GripSum / axle.Count : baseline;
}
} // namespace

void SimulationSurfaceResponse::Reset() noexcept
{
    State = {};
    Epoch = 0;
    HasEpoch = false;
    Last = {};
}

void SimulationSurfaceResponse::Suspend() noexcept
{
    Reset();
}

SimulationSurfaceOutput SimulationSurfaceResponse::Advance(
    const SimulationSurfaceFrame& frame) noexcept
{
    // Qualify the entire input before consuming any points. A malformed
    // accepted probe may not partially advance the other live corners.
    const auto measured = Measure(frame);
    if (!measured.Valid)
    {
        Suspend();
        return Last;
    }
    if (!HasEpoch || Epoch != frame.ContactEpoch)
    {
        Reset();
        HasEpoch = true;
        Epoch = frame.ContactEpoch;
    }

    const double elapsed = frame.Ground.DeltaSeconds;
    // Angular velocity is supplementary travel evidence. An out-of-domain
    // value may not authorize pickup/cleaning, but must not remove real
    // current contact or direct surface grip at a fast-spinning chassis.
    const bool yawUsable = std::isfinite(frame.YawRadiansPerSecond) &&
        std::abs(frame.YawRadiansPerSecond) <= MaximumSurfaceYawRadiansPerSecond;
    SimulationSurfaceOutput output;
    output.Valid = true;
    output.HasDriveContact = measured.HasDriveContact;
    output.QualifiedProbes = measured.QualifiedCount;
    FootprintAggregate front;
    FootprintAggregate rear;
    for (unsigned i = 0; i < State.size(); ++i)
    {
        auto& state = State[i];
        auto& corner = output.Corners[i];
        if (!measured.Qualified[i] || !measured.HasDriveContact)
        {
            // A retained residue is not permission to draw a travel chord
            // through an airborne/missing/insufficiently supported frame.
            state.HasConsecutivePoint = false;
            if (state.HasHistory)
            {
                state.UnobservedSeconds = std::min(MaximumTrackedGapSeconds,
                    state.UnobservedSeconds + elapsed);
                if (state.UnobservedSeconds > PickupContinuityLimitSeconds + 1.0e-9)
                    state.Pickup = 0.0;
            }
            // Previous observations are never available as current grip.
            corner.Pickup = state.Pickup;
            corner.UnobservedSeconds = state.UnobservedSeconds;
            continue;
        }

        corner.Qualified = true;
        corner.DistancePastPavementCm = measured.DistancePastPavement[i];
        corner.ShoulderExposure = ShoulderExposure(corner.DistancePastPavementCm);
        const auto& point = frame.Points[i];
        const TravelResult travel = !yawUsable
            ? TravelResult{SurfaceTravelEvidence::Discontinuity, 0.0}
            : state.HasConsecutivePoint
                ? AdmitTravel(point, state.PreviousX, state.PreviousY,
                    state.PreviousChassisSpeed, state.PreviousChassisYaw, frame)
                : TravelResult{SurfaceTravelEvidence::Baseline, 0.0};
        corner.TravelEvidence = travel.Evidence;
        corner.ObservedPlanarTravelCm = travel.Distance;
        const auto pickup = AdvancePickup(state.Pickup, state.PreviousExposure,
            corner.ShoulderExposure, travel.Distance);
        // Rebase after an implausible jump; it changes current direct
        // geometry, but neither invents contaminating travel nor washes
        // away retained residue. A subsequent real pair can advance again.
        state.HasConsecutivePoint = yawUsable;
        state.PreviousX = point.X;
        state.PreviousY = point.Y;
        state.PreviousExposure = corner.ShoulderExposure;
        state.PreviousChassisSpeed = frame.PlanarSpeedCmPerSecond;
        state.PreviousChassisYaw = frame.YawRadiansPerSecond;
        state.Pickup = pickup.End;
        state.UnobservedSeconds = 0.0;
        state.HasHistory = true;
        corner.Pickup = pickup.End;
        corner.GripMultiplier = 1.0 -
            DirectGripLoss * corner.ShoulderExposure - PickupGripLoss * pickup.Mean;
        auto& axle = i < 2 ? front : rear;
        axle.Observe(corner.GripMultiplier, corner.ShoulderExposure, pickup.Mean);
    }

    const int count = front.Count + rear.Count;
    if (count > 0)
    {
        output.ShoulderFraction = (front.ShoulderSum + rear.ShoulderSum) / count;
        output.MeanPickup = (front.PickupSum + rear.PickupSum) / count;
        output.GripMultiplier = (front.GripSum + rear.GripSum) / count;
        output.FrontGripMultiplier = MeanAxleGrip(front, output.GripMultiplier);
        output.RearGripMultiplier = MeanAxleGrip(rear, output.GripMultiplier);
        // Whole-vehicle grip already sees the mixed footprint. Only an
        // unusually low rear share can constrain the separate rear-drive
        // ceiling; a clean rear axle cannot create more total grip.
        output.RearGripRelativeCeiling = std::min(
            1.0, output.RearGripMultiplier / output.GripMultiplier);
        output.MotorMultiplier = 1.0 - DirectMotorLoss * output.ShoulderFraction -
            PickupMotorLoss * output.MeanPickup;
        output.RollingResistanceMultiplier = measured.ContactScale *
            std::min(RoadLoadOffPavementResistance,
                1.0 + DirectRollingIncrease * output.ShoulderFraction +
                    PickupRollingIncrease * output.MeanPickup);
    }

    Last = output;
    return Last;
}
} // namespace latebrake
