#pragma once

#include <algorithm>
#include <cmath>
#include <limits>

namespace latebrake
{
// Run-local advisory estimate from actual chassis planar speed, rather than
// input demand or a presumed friction/road coefficient. In-game only: not
// suitable for real vehicle braking decisions, awards or saved records.
struct BrakeDistanceSample final
{
    double DeltaSeconds = 0.0;
    double PlanarSpeedCmPerSecond = 0.0;
    double ForwardSpeedCmPerSecond = 0.0;
    bool Braking = false;
};

// Observation availability only, never a brake controller or collision verdict.
enum class BrakeProjectionEvidence
{
    NoContinuousSample,
    AwaitingStableRate,
    RateChanging,
    DistanceOutOfRange,
    Available
};

class ObservedBrakeDistance final
{
public:
    static constexpr double MinFrameSeconds = 0.001;
    static constexpr double MaxFrameSeconds = 0.25;
    static constexpr double MinPlanarSpeedCmPerSecond = 900.0;
    static constexpr double MaxPlanarSpeedCmPerSecond = 10000.0;
    static constexpr double MinimumForwardFraction = 0.88;
    static constexpr double MinDecelerationCmPerSecondSquared = 75.0;
    static constexpr double MaxDecelerationCmPerSecondSquared = 2000.0;
    static constexpr double SmoothingSeconds = 0.22;
    static constexpr double MinimumConfirmedSeconds = 0.12;
    // Relative variation is a heuristic for this game's advisory, not a
    // statistical certainty, calibrated safe stopping range, or tire grip.
    static constexpr double MaximumRelativeRateSpread = 0.20;
    static constexpr double MaximumRelativeLatestRateOffset = 0.30;
    static constexpr double MaxAdvisoryDistanceMeters = 2000.0;

    void Reset() noexcept { Suspend(); }

    // No delayed, stale estimate after release, drift, collision, invalid
    // physics, recover, restart, pause or OS focus interruption.
    void Suspend() noexcept
    {
        HasPrevious = false;
        PreviousPlanarSpeed = 0.0;
        SmoothedDeceleration = 0.0;
        RateVariance = 0.0;
        ConfirmedSeconds = 0.0;
        ConsecutivePairs = 0;
        StablePairs = 0;
        LiveDistanceMeters = 0.0;
        LiveEstimate = false;
        Evidence = BrakeProjectionEvidence::NoContinuousSample;
    }

    bool Observe(const BrakeDistanceSample sample) noexcept
    {
        const double speed = sample.PlanarSpeedCmPerSecond;
        const double forward = sample.ForwardSpeedCmPerSecond;
        if (!sample.Braking || !std::isfinite(sample.DeltaSeconds) ||
            sample.DeltaSeconds < MinFrameSeconds ||
            sample.DeltaSeconds > MaxFrameSeconds ||
            !std::isfinite(speed) ||
            speed < MinPlanarSpeedCmPerSecond ||
            speed > MaxPlanarSpeedCmPerSecond ||
            !std::isfinite(forward) || forward < 0.0 ||
            forward > speed + 5.0 ||
            forward < speed * MinimumForwardFraction)
        {
            Suspend();
            return false;
        }

        if (!HasPrevious)
        {
            PreviousPlanarSpeed = speed;
            HasPrevious = true;
            Evidence = BrakeProjectionEvidence::AwaitingStableRate;
            return false; // one instantaneous velocity is not deceleration
        }

        const double deceleration =
            (PreviousPlanarSpeed - speed) / sample.DeltaSeconds;
        PreviousPlanarSpeed = speed;
        if (!std::isfinite(deceleration) ||
            deceleration < MinDecelerationCmPerSecondSquared ||
            deceleration > MaxDecelerationCmPerSecondSquared)
        {
            Suspend();
            return false; // spike, acceleration or stalled deceleration
        }

        if (ConsecutivePairs == 0)
        {
            SmoothedDeceleration = deceleration;
            RateVariance = 0.0;
        }
        else
        {
            // Exact exponential weighting for an interval where the
            // measured deceleration is constant. The variance recurrence
            // is centered: unlike E[x*x]-E[x]^2 it does not subtract two
            // near-equal squared rates during steady braking.
            const double scaledStep = sample.DeltaSeconds / SmoothingSeconds;
            const double retain = std::exp(-scaledStep);
            const double weight = -std::expm1(-scaledStep);
            const double difference = deceleration - SmoothedDeceleration;
            RateVariance = retain * (RateVariance + weight * difference * difference);
            SmoothedDeceleration += weight * difference;
        }
        if (ConsecutivePairs < std::numeric_limits<int>::max())
        {
            ++ConsecutivePairs;
        }

        const double spreadLimit = MaximumRelativeRateSpread * SmoothedDeceleration;
        const bool steady = RateVariance <= spreadLimit * spreadLimit &&
            std::abs(deceleration - SmoothedDeceleration) <=
                MaximumRelativeLatestRateOffset * SmoothedDeceleration;
        if (steady)
        {
            ConfirmedSeconds = std::min(300.0, ConfirmedSeconds + sample.DeltaSeconds);
            if (StablePairs < std::numeric_limits<int>::max())
                ++StablePairs;
        }
        else
        {
            // Keep only the admitted rate moments so later stable evidence
            // can recover; never continue to show the old projection.
            ConfirmedSeconds = 0.0;
            StablePairs = 0;
        }

        // v^2 / 2a is only a *current-rate* braking projection. It does not
        // know upcoming corner geometry, impacts, grip changes or latency.
        const double meters = 0.01 * speed * speed /
            (2.0 * SmoothedDeceleration);
        if (!std::isfinite(meters) || meters < 0.0 ||
            meters > MaxAdvisoryDistanceMeters)
        {
            Suspend();
            Evidence = BrakeProjectionEvidence::DistanceOutOfRange;
            return false;
        }
        LiveEstimate = ConsecutivePairs >= 3 && StablePairs >= 3 &&
            ConfirmedSeconds + 1.0e-12 >= MinimumConfirmedSeconds;
        Evidence = !steady ? BrakeProjectionEvidence::RateChanging :
            LiveEstimate ? BrakeProjectionEvidence::Available :
            BrakeProjectionEvidence::AwaitingStableRate;
        LiveDistanceMeters = LiveEstimate ? meters : 0.0;
        return true;
    }

    bool HasLiveEstimate() const noexcept { return LiveEstimate; }
    double GetDistanceMeters() const noexcept
    {
        return LiveEstimate ? LiveDistanceMeters : 0.0;
    }
    double GetObservedDecelerationMetersPerSecondSquared() const noexcept
    {
        return LiveEstimate ? SmoothedDeceleration * 0.01 : 0.0;
    }
    int GetConsecutivePairs() const noexcept { return ConsecutivePairs; }
    BrakeProjectionEvidence GetEvidence() const noexcept { return Evidence; }

private:
    double PreviousPlanarSpeed = 0.0;
    double SmoothedDeceleration = 0.0;
    double RateVariance = 0.0;
    double ConfirmedSeconds = 0.0;
    double LiveDistanceMeters = 0.0;
    int ConsecutivePairs = 0;
    int StablePairs = 0;
    bool HasPrevious = false;
    bool LiveEstimate = false;
    BrakeProjectionEvidence Evidence = BrakeProjectionEvidence::NoContinuousSample;
};
} // namespace latebrake
