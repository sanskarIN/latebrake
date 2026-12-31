#pragma once

#include "Vehicles/ChassisGroundContactTraction.h"

#include <algorithm>
#include <cmath>

namespace latebrake
{
// Conservative player-pawn estimate derived from adjacent measured planar
// velocity observations. Not a spring/contact solver, and never grants
// more rear-drive authority than the existing whole-chassis contact scale.
struct LongitudinalTransferSample final
{
    double DeltaSeconds = 0.0;
    double VelocityXCmPerSecond = 0.0;
    double VelocityYCmPerSecond = 0.0;
    double ForwardX = 1.0;
    double ForwardY = 0.0;
    ChassisGroundContactOutput Ground{};
};

struct LongitudinalTransferOutput final
{
    bool HasEstimate = false;
    double AccelerationCmPerSecondSquared = 0.0;
    double FrontWeightFraction = 0.5;
    double RearWeightFraction = 0.5;
    double RearDriveScale = 0.0;
};

inline constexpr double TransferMinFrameSeconds = 0.0001;
inline constexpr double TransferMaxSpeedCmPerSecond = 15000.0;
inline constexpr double TransferMaxAccelerationCmPerSecondSquared = 2500.0;
inline constexpr double TransferMinHeadingCosine = 0.95;
inline constexpr double TransferMinimumAxleFraction = 0.20;
inline constexpr double TransferRestFrontFraction = 0.5;
inline constexpr double TransferBodyHeightCm = 48.0;
inline constexpr double TransferWheelbaseCm = 244.0; // existing pawn probe spacing
inline constexpr double TransferGravityCmPerSecondSquared = 980.665;
inline constexpr double TransferResponsePerSecond = 12.0;

class LongitudinalLoadTransfer final
{
public:
    void Suspend() noexcept
    {
        HaveBaseline = false;
        FilteredAcceleration = 0.0;
    }

    LongitudinalTransferOutput Observe(const LongitudinalTransferSample& s) noexcept
    {
        const bool validContact = s.Ground.Valid && s.Ground.HasDriveContact &&
            s.Ground.SupportingProbes >= 2 && s.Ground.SupportingProbes <= 4 &&
            std::isfinite(s.Ground.ContactTractionScale) &&
            s.Ground.ContactTractionScale > 0.0 && s.Ground.ContactTractionScale <= 1.0;
        const double baselineScale = validContact ? s.Ground.ContactTractionScale : 0.0;
        const LongitudinalTransferOutput fallback{false, 0.0,
            TransferRestFrontFraction, 1.0 - TransferRestFrontFraction, baselineScale};
        if (!validContact || s.Ground.SupportingProbes != 4 ||
            !std::isfinite(s.DeltaSeconds) ||
            s.DeltaSeconds < TransferMinFrameSeconds ||
            s.DeltaSeconds > ChassisContactMaxFrameSeconds ||
            !std::isfinite(s.VelocityXCmPerSecond) || !std::isfinite(s.VelocityYCmPerSecond) ||
            std::abs(s.VelocityXCmPerSecond) > TransferMaxSpeedCmPerSecond ||
            std::abs(s.VelocityYCmPerSecond) > TransferMaxSpeedCmPerSecond ||
            !std::isfinite(s.ForwardX) || !std::isfinite(s.ForwardY) ||
            std::abs(s.ForwardX) > 1.001 || std::abs(s.ForwardY) > 1.001)
        {
            Suspend();
            return fallback;
        }

        const double length = std::hypot(s.ForwardX, s.ForwardY);
        // The player chassis is pitch/roll constrained. Tiny or strongly
        // nonhorizontal projections are unsuitable for a planar estimate.
        if (length < 0.95 || length > 1.001)
        {
            Suspend();
            return fallback;
        }
        const double fx = s.ForwardX / length;
        const double fy = s.ForwardY / length;
        if (!HaveBaseline)
        {
            Capture(s, fx, fy);
            return fallback;
        }

        const double headingCosine = fx * PreviousForwardX + fy * PreviousForwardY;
        // Project world delta-v on the midpoint heading. Taking a
        // difference of body-frame speeds instead would confuse a heading
        // change at constant world velocity with longitudinal acceleration.
        const double meanX = fx + PreviousForwardX;
        const double meanY = fy + PreviousForwardY;
        const double dvx = s.VelocityXCmPerSecond - PreviousVelocityX;
        const double dvy = s.VelocityYCmPerSecond - PreviousVelocityY;
        Capture(s, fx, fy);
        if (headingCosine < TransferMinHeadingCosine)
        {
            FilteredAcceleration = 0.0;
            return fallback;
        }
        const double acceleration =
            (dvx * meanX + dvy * meanY) / (std::hypot(meanX, meanY) * s.DeltaSeconds);
        if (!std::isfinite(acceleration) ||
            std::abs(acceleration) > TransferMaxAccelerationCmPerSecondSquared)
        {
            // Rebase at this sample after an impulse/dropout; never turn
            // a collision into an arbitrary grip penalty for later frames.
            FilteredAcceleration = 0.0;
            return fallback;
        }

        const double response = -std::expm1(-TransferResponsePerSecond * s.DeltaSeconds);
        FilteredAcceleration += (acceleration - FilteredAcceleration) * response;
        const double front = std::clamp(TransferRestFrontFraction -
            FilteredAcceleration * TransferBodyHeightCm /
                (TransferWheelbaseCm * TransferGravityCmPerSecondSquared),
            TransferMinimumAxleFraction, 1.0 - TransferMinimumAxleFraction);
        const double rear = 1.0 - front;
        const double rearRatio = rear / (1.0 - TransferRestFrontFraction);
        return {true, FilteredAcceleration, front, rear,
            baselineScale * std::min(1.0, rearRatio)};
    }

private:
    void Capture(const LongitudinalTransferSample& s, double fx, double fy) noexcept
    {
        PreviousVelocityX = s.VelocityXCmPerSecond;
        PreviousVelocityY = s.VelocityYCmPerSecond;
        PreviousForwardX = fx;
        PreviousForwardY = fy;
        HaveBaseline = true;
    }

    bool HaveBaseline = false;
    double PreviousVelocityX = 0.0;
    double PreviousVelocityY = 0.0;
    double PreviousForwardX = 1.0;
    double PreviousForwardY = 0.0;
    double FilteredAcceleration = 0.0;
};
} // namespace latebrake
