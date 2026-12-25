#include "Vehicles/SimulationBrakeGrade.h"

#include "Vehicles/GripLimitedBraking.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace latebrake
{
namespace
{
constexpr double GradeMinimumPlaneNormalZ = 0.87;
constexpr double GradeWithinFrameNormalCosine = 0.985;
constexpr double GradeAcrossFrameNormalCosine = 0.996;
constexpr double GradeUnitLengthTolerance = 1.0e-3;
constexpr double GradeSameProbeNormalTolerance = 1.0e-6;
constexpr double GradeMinimumLongitudinalRatio = 0.015;
constexpr double GradeMaximumLongitudinalRatio = 0.35;
constexpr double GradeMaximumFrameChangeRatio = 0.045;
constexpr double GradeMinimumConfirmationSeconds = 0.060;
constexpr double GradeMaximumConfirmationSeconds = 1.0;
constexpr double GradeMinimumConsistentSpeedCmPerSecond = 18.0;
constexpr double GradeMaximumNormalSpeedBase = 160.0;
constexpr double GradeMaximumNormalSpeedFraction = 0.012;
constexpr double GradeGravityCmPerSecondSquared = 980.665;

struct HeadingProjection final
{
    bool Valid = false;
    double X = 0.0;
    double Y = 0.0;
    double PlanarSpeed = 0.0;
};

HeadingProjection MeasurePlanarHeading(const SimulationBrakeGradeFrame& frame) noexcept
{
    if (!std::isfinite(frame.HeadingX) || !std::isfinite(frame.HeadingY) ||
        !std::isfinite(frame.VelocityX) || !std::isfinite(frame.VelocityY) ||
        !std::isfinite(frame.VelocityZ) ||
        std::abs(frame.HeadingX) > 1.001 || std::abs(frame.HeadingY) > 1.001 ||
        std::abs(frame.VelocityX) > MaximumBrakeSpeedCmPerSecond ||
        std::abs(frame.VelocityY) > MaximumBrakeSpeedCmPerSecond ||
        std::abs(frame.VelocityZ) > MaximumBrakeSpeedCmPerSecond)
        return {};

    const double length = std::hypot(frame.HeadingX, frame.HeadingY);
    if (length < 0.95 || length > 1.001)
        return {};
    const double x = frame.HeadingX / length;
    const double y = frame.HeadingY / length;
    const double speed = x * frame.VelocityX + y * frame.VelocityY;
    if (std::abs(speed) > MaximumBrakeSpeedCmPerSecond)
        return {};
    return {true, x, y, speed};
}

double Dot(const BrakeGradeNormal& lhs, const BrakeGradeNormal& rhs) noexcept
{
    return lhs.X * rhs.X + lhs.Y * rhs.Y + lhs.Z * rhs.Z;
}

bool UnitObservedNormal(const BrakeGradeNormal& normal, double groundZ) noexcept
{
    return normal.Available && std::isfinite(normal.X) &&
        std::isfinite(normal.Y) && std::isfinite(normal.Z) &&
        std::abs(normal.X) <= 1.0 && std::abs(normal.Y) <= 1.0 &&
        normal.Z >= 0.0 && normal.Z <= 1.0 &&
        std::abs(Dot(normal, normal) - 1.0) <= GradeUnitLengthTolerance &&
        std::abs(normal.Z - groundZ) <= GradeSameProbeNormalTolerance;
}

BrakeGradeNormal Normalize(const BrakeGradeNormal& normal) noexcept
{
    const double squared = Dot(normal, normal);
    if (!std::isfinite(squared) || squared <= 0.0)
        return {};
    const double inverse = 1.0 / std::sqrt(squared);
    return {true, normal.X * inverse, normal.Y * inverse, normal.Z * inverse};
}

struct QualifiedPlane final
{
    bool Valid = false;
    bool EnoughSupport = false;
    bool Agrees = false;
    int Count = 0;
    BrakeGradeNormal Average{};
};

QualifiedPlane EstimateSupportedPlane(const SimulationBrakeGradeFrame& frame) noexcept
{
    const auto ground = EvaluateChassisGroundContact(frame.Ground);
    if (!ground.Valid)
        return {};

    std::array<BrakeGradeNormal, 4> normals{};
    int count = 0;
    int front = 0;
    int rear = 0;
    for (unsigned i = 0; i < frame.Ground.Probes.size(); ++i)
    {
        if (!frame.Ground.Probes[i].Hit)
            continue;

        // Keep the same support thresholds as the real vehicle's ground
        // authority; never interpret an unqualified block or wall ray.
        ChassisGroundContactSample one = frame.Ground;
        one.Probes = {};
        one.Probes[i] = frame.Ground.Probes[i];
        const auto observed = EvaluateChassisGroundContact(one);
        if (!observed.Valid)
            return {};
        if (observed.SupportingProbes != 1)
            continue;
        const auto& normal = frame.Normals[i];
        if (!UnitObservedNormal(normal, frame.Ground.Probes[i].GroundNormalZ))
            return {};

        normals[static_cast<unsigned>(count)] = Normalize(normal);
        ++count;
        if (i < 2)
            ++front;
        else
            ++rear;
    }
    if (count != ground.SupportingProbes)
        return {};

    const bool sufficient = ground.HasDriveContact && count >= 3 && front > 0 && rear > 0;
    if (!sufficient)
        return {true, false, false, count, {}};

    BrakeGradeNormal sum{};
    for (int i = 0; i < count; ++i)
    {
        const auto& measured = normals[static_cast<unsigned>(i)];
        if (!measured.Available || measured.Z < GradeMinimumPlaneNormalZ)
            return {true, true, false, count, {}};
        // A chassis straddling a crest, curb or inconsistent collision
        // ramp must not invent a mean plane between incompatible hits.
        for (int j = 0; j < i; ++j)
        {
            if (Dot(measured, normals[static_cast<unsigned>(j)]) <
                GradeWithinFrameNormalCosine)
                return {true, true, false, count, {}};
        }
        sum.X += measured.X;
        sum.Y += measured.Y;
        sum.Z += measured.Z;
    }
    const auto mean = Normalize(sum);
    return {true, true, mean.Available, count, mean};
}

bool StableRoadMotion(const SimulationBrakeGradeFrame& frame,
                      const BrakeGradeNormal& plane,
                      const HeadingProjection& heading,
                      const BrakeRoadTangentOutput& tangent) noexcept
{
    if (!tangent.Valid || std::abs(tangent.LongitudinalCmPerSecond) >
            MaximumBrakeSpeedCmPerSecond)
        return false;
    const double transverseToRoad = plane.X * frame.VelocityX +
        plane.Y * frame.VelocityY + plane.Z * frame.VelocityZ;
    const double planarMagnitude = std::hypot(frame.VelocityX, frame.VelocityY);
    const double allowedNormalSpeed =
        GradeMaximumNormalSpeedBase + GradeMaximumNormalSpeedFraction * planarMagnitude;
    if (std::abs(transverseToRoad) > allowedNormalSpeed)
        return false;

    // A nearly stationary vertical bounce cannot supply brake direction,
    // and an unsupported direction change cannot reverse the usual policy.
    const double signedTangentSpeed = tangent.LongitudinalCmPerSecond;
    const bool nearPlanarStop = std::abs(heading.PlanarSpeed) <=
        GradeMinimumConsistentSpeedCmPerSecond;
    if (nearPlanarStop && std::abs(signedTangentSpeed) >
            GradeMinimumConsistentSpeedCmPerSecond)
        return false;
    if (!nearPlanarStop &&
        std::signbit(signedTangentSpeed) != std::signbit(heading.PlanarSpeed))
        return false;

    return true;
}
} // namespace

void SimulationBrakeGrade::ClearHistory() noexcept
{
    HasEvidence = false;
    Epoch = 0;
    PriorPlane = {};
    PriorGrade = 0.0;
    AgreedSeconds = 0.0;
    ConsecutivePairs = 0;
}

void SimulationBrakeGrade::Reset() noexcept
{
    ClearHistory();
    Last = {};
}

void SimulationBrakeGrade::Suspend() noexcept
{
    Reset();
}

SimulationBrakeGradeOutput SimulationBrakeGrade::Advance(
    const SimulationBrakeGradeFrame& frame) noexcept
{
    const auto heading = MeasurePlanarHeading(frame);
    const auto plane = EstimateSupportedPlane(frame);
    if (!heading.Valid || !plane.Valid)
    {
        Suspend();
        return Last;
    }
    SimulationBrakeGradeOutput next;
    next.Valid = true;
    next.SupportingNormals = plane.Count;
    next.PlanarSpeedCmPerSecond = heading.PlanarSpeed;
    if (!plane.EnoughSupport || !plane.Agrees)
    {
        ClearHistory();
        next.Phase = plane.EnoughSupport
            ? SimulationBrakeGradePhase::DisagreedSurface
            : SimulationBrakeGradePhase::InsufficientSupport;
        Last = next;
        return Last;
    }

    const auto& n = plane.Average;
    const double grade = -(n.X * heading.X + n.Y * heading.Y) / n.Z;
    next.Grade = grade;
    if (std::abs(grade) < GradeMinimumLongitudinalRatio)
    {
        ClearHistory();
        next.Phase = SimulationBrakeGradePhase::Flat;
        Last = next;
        return Last;
    }
    const auto tangent = MeasureBrakeRoadTangent({
        heading.X, heading.Y, n.X, n.Y, n.Z,
        frame.VelocityX, frame.VelocityY, frame.VelocityZ});
    if (std::abs(grade) > GradeMaximumLongitudinalRatio ||
        !StableRoadMotion(frame, n, heading, tangent))
    {
        ClearHistory();
        next.Phase = SimulationBrakeGradePhase::DisagreedSurface;
        Last = next;
        return Last;
    }

    // No capture through a gap or a newly observed plane. Require pairs
    // with both raw support and current, same-direction geometry, not
    // an independent wall clock or an arbitrarily decayed older normal.
    const bool continuing = HasEvidence && Epoch == frame.ContactEpoch &&
        Dot(PriorPlane, n) >= GradeAcrossFrameNormalCosine &&
        std::signbit(PriorGrade) == std::signbit(grade) &&
        std::abs(PriorGrade - grade) <= GradeMaximumFrameChangeRatio;
    if (continuing)
    {
        AgreedSeconds = std::min(GradeMaximumConfirmationSeconds,
            AgreedSeconds + frame.Ground.DeltaSeconds);
        if (ConsecutivePairs < std::numeric_limits<int>::max())
            ++ConsecutivePairs;
    }
    else
    {
        AgreedSeconds = 0.0;
        ConsecutivePairs = 0;
    }
    HasEvidence = true;
    Epoch = frame.ContactEpoch;
    PriorPlane = n;
    PriorGrade = grade;

    next.ConfirmedSeconds = AgreedSeconds;
    next.UseRoadTangent = ConsecutivePairs >= 2 &&
        AgreedSeconds + 1.0e-12 >= GradeMinimumConfirmationSeconds;
    next.Phase = next.UseRoadTangent
        ? SimulationBrakeGradePhase::RoadTangent
        : SimulationBrakeGradePhase::Pending;
    if (next.UseRoadTangent)
    {
        next.Tangent = tangent;
        next.GravityAlongTangentCmPerSecondSquared =
            -GradeGravityCmPerSecondSquared * tangent.DirectionZ;
    }
    Last = next;
    return Last;
}
} // namespace latebrake
