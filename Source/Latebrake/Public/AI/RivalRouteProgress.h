#pragma once

#include <algorithm>
#include <cmath>

namespace latebrake
{
// Pure C++20 route bookkeeping for the experimental autonomous car.
// Waypoint progress is approximate; it is not an authoritative race result.
struct RouteObservation final
{
    bool Advanced = false;
    bool NeedsRecovery = false;
    bool Completed = false;
};

class RivalRouteProgress final
{
public:
    // Keep the number of autonomous teleports within an observable, bounded
    // session budget. Never request a recovery without recording it.
    static constexpr int MaxRecoveries = 100000;

    // Besides the original stationary trigger, recognize a rival moving
    // against a wall or circling without materially getting closer to its
    // NEXT waypoint. This is approximate AI recovery, never player timing.
    static constexpr double NoApproachRecoverSeconds = 8.0;
    static constexpr double MeaningfulApproachCm = 260.0;
    static constexpr double NoApproachMinSpeedCmPerSecond = 450.0;
    static constexpr double NoApproachMaxFrameSeconds = 0.10;
    static constexpr double MaxQualifiedWaypointDistanceCm = 50000.0;

    // Shared by the production actor BEFORE sampling its directional
    // motion trace and by the route-credit state machine. One frame
    // hitch is neither evidence of a valid gate crossing nor a safe
    // contiguous physics observation. No engine or heap dependencies.
    static bool HasQualifiedFrameTime(double deltaSeconds) noexcept
    {
        return std::isfinite(deltaSeconds) && deltaSeconds > 0.0 &&
            deltaSeconds <= NoApproachMaxFrameSeconds;
    }

    explicit RivalRouteProgress(int waypointCount = 4, int requiredLaps = 3) noexcept
        : WaypointCount(std::clamp(waypointCount, 1, 256)),
          RequiredLaps(std::clamp(requiredLaps, 1, 100))
    {
    }

    // Reconfigure when switching quick races/career rounds. All route,
    // recovery and stuck-timer state belongs to the previous attempt and
    // must not leak into the new event's lap count.
    void Configure(int waypointCount, int requiredLaps) noexcept
    {
        WaypointCount = std::clamp(waypointCount, 1, 256);
        RequiredLaps = std::clamp(requiredLaps, 1, 100);
        Reset();
    }

    void Reset() noexcept
    {
        NextWaypoint = 0;
        CompletedLaps = 0;
        StationarySeconds = 0.0;
        ResetApproachWindow();
        Recoveries = 0;
        SuccessfulRecoveries = 0;
        FailedRecoveries = 0;
        RecoveryPending = false;
    }

    // Pause, focus loss, menu, invalid chassis and session suspension are
    // breaks in physical observation, NOT evidence that a rival was stuck.
    // Keep waypoint/lap credit and the finite pending teleport ledger,
    // but require an entirely fresh observed interval for any recovery.
    void SuspendObservation() noexcept
    {
        StationarySeconds = 0.0;
        ResetApproachWindow();
    }

    // The live caller can keep expensive projected occupancy out of
    // normal ticks. This is a conservative lookahead, not an attempt:
    // a verified gate, real approach, or traffic can still cancel it.
    bool MayRequestRecoveryOnNextFrame(double deltaSeconds) const noexcept
    {
        if (RecoveryPending || IsFinished() || Recoveries >= MaxRecoveries ||
            !HasQualifiedFrameTime(deltaSeconds))
        {
            return false;
        }
        return StationarySeconds + deltaSeconds >= 8.0 - 1.0e-9 ||
            NoApproachSeconds + deltaSeconds >= NoApproachRecoverSeconds - 1.0e-9;
    }

    // Legacy distance-only route telemetry is retained for portable
    // consumers. The real physical rival must use ObserveVerifiedGate
    // below: mere proximity is never proof of a forward checkpoint pass.
    RouteObservation Observe(double distanceCm, double speedCmPerSecond,
                             double deltaSeconds) noexcept
    {
        return ObserveCore(distanceCm, speedCmPerSecond, deltaSeconds,
                           false, false, false, true);
    }

    RouteObservation ObserveVerifiedGate(
        double distanceCm, double speedCmPerSecond,
        double deltaSeconds, bool forwardPlaneCrossed,
        bool observationBlockedByTraffic = false,
        bool permitsRecoveryRequest = true) noexcept
    {
        return ObserveCore(distanceCm, speedCmPerSecond, deltaSeconds,
                           true, forwardPlaneCrossed, observationBlockedByTraffic,
                           permitsRecoveryRequest);
    }

private:
    RouteObservation ObserveCore(
        double distanceCm, double speedCmPerSecond, double deltaSeconds,
        bool requiresPlaneCrossing, bool forwardPlaneCrossed,
        bool observationBlockedByTraffic, bool permitsRecoveryRequest) noexcept
    {
        // Until the engine has reported the outcome, a pending recovery
        // cannot silently advance a waypoint or trigger another attempt.
        if (RecoveryPending || IsFinished() ||
            !std::isfinite(distanceCm) || distanceCm < 0.0 ||
            !std::isfinite(speedCmPerSecond) || speedCmPerSecond < 0.0 ||
            !std::isfinite(deltaSeconds) || deltaSeconds <= 0.0)
        {
            // Invalid real physics cannot be evidence of continuous
            // stationary or moving observation across the interruption.
            if (requiresPlaneCrossing) StationarySeconds = 0.0;
            ResetApproachWindow();
            return {};
        }

        // The actual Unreal rival uses ObserveVerifiedGate, not the old
        // offline distance-only Observe API. Both real checkpoint credit
        // AND recovery require bounded consecutive physics samples.
        // In particular, an 8-second renderer hitch must NEVER count as
        // eight seconds of physical stall, nor award a crossed gate.
        // Keep legacy Observe behavior for backwards-compatible replay
        // of historical synthetic route tests, not production scoring.
        if (requiresPlaneCrossing &&
            !HasQualifiedFrameTime(deltaSeconds))
        {
            StationarySeconds = 0.0;
            ResetApproachWindow();
            return {};
        }

        if ((requiresPlaneCrossing && forwardPlaneCrossed) ||
            (!requiresPlaneCrossing && distanceCm <= 440.0))
        {
            StationarySeconds = 0.0;
            ResetApproachWindow();
            ++NextWaypoint;
            if (NextWaypoint == WaypointCount)
            {
                NextWaypoint = 0;
                ++CompletedLaps;
            }
            return {true, false, IsFinished()};
        }

        // Courtesy braking or unavailable player observation is not proof
        // of a stuck car. Require a fresh consecutive stall window after
        // traffic clears; never delay a gate already verified above.
        if (requiresPlaneCrossing && observationBlockedByTraffic)
        {
            SuspendObservation();
            return {};
        }

        bool noApproachStall = false;
        if (speedCmPerSecond >= 80.0)
        {
            // Preserve the original low-speed recovery behavior. A moving
            // car can still be stranded if it never gets closer to the
            // waypoint (wheelspin, sideways wall slides, endless circling).
            StationarySeconds = 0.0;
            if (speedCmPerSecond >= NoApproachMinSpeedCmPerSecond &&
                speedCmPerSecond <= 10000.0 &&
                deltaSeconds <= NoApproachMaxFrameSeconds &&
                distanceCm <= MaxQualifiedWaypointDistanceCm)
            {
                if (!HasApproachReference)
                {
                    ApproachReferenceDistanceCm = distanceCm;
                    HasApproachReference = true;
                    NoApproachSeconds = 0.0;
                }
                // Only REAL distance improvement counts, not world speed,
                // sideways slip, reversing or motion away from the gate.
                if (distanceCm <=
                    ApproachReferenceDistanceCm - MeaningfulApproachCm)
                {
                    ApproachReferenceDistanceCm = distanceCm;
                    NoApproachSeconds = 0.0;
                }
                else
                {
                    NoApproachSeconds = std::min(
                        NoApproachRecoverSeconds,
                        NoApproachSeconds + deltaSeconds);
                }
                noApproachStall = NoApproachSeconds >=
                    NoApproachRecoverSeconds - 1.0e-9;
            }
            else
            {
                // A hitch, implausible distance or marginal speed cannot
                // be interpreted as evidence of continuous failed travel.
                ResetApproachWindow();
            }
        }
        else
        {
            ResetApproachWindow();
            // The original eight-second low-speed stall still qualifies,
            // including the existing bounded, synchronously audited
            // attempt path.
            StationarySeconds = std::min(8.0,
                StationarySeconds + deltaSeconds);
        }

        // Repeated valid 0.10s physics frames may represent 8.0s as
        // 7.999999999999988 due to binary floating-point rounding. The
        // nanosecond tolerance is far below one frame and cannot turn a
        // single hitch into a recovery (that was rejected above).
        if (StationarySeconds >= 8.0 - 1.0e-9 || noApproachStall)
        {
            StationarySeconds = 0.0;
            ResetApproachWindow();
            // An unavailable or occupied landing is not an engine
            // attempt. Do not allocate a budget slot or a pending result;
            // require another fresh observation window before retry.
            if (!permitsRecoveryRequest)
            {
                return {};
            }
            // The telemetry counter and the actual teleport request must
            // never diverge. Once the finite budget is exhausted the rival
            // remains stopped instead of receiving free untracked recoveries.
            if (Recoveries >= MaxRecoveries)
            {
                return {};
            }
            ++Recoveries;
            RecoveryPending = true;
            return {false, true, false};
        }
        return {};
    }

public:
    // Caller must synchronously report the actual verified Unreal teleport
    // outcome; repeated or unsolicited results cannot modify telemetry.
    // Every issued request consumes one finite budget slot regardless of
    // success. A failed move may be retried only after a fresh 8s stall.
    bool ReportRecoveryResult(bool enginePlacementVerified) noexcept
    {
        if (!RecoveryPending)
        {
            return false;
        }
        RecoveryPending = false;
        if (enginePlacementVerified)
        {
            ++SuccessfulRecoveries;
        }
        else
        {
            ++FailedRecoveries;
        }
        return true;
    }

    double NoApproachObservationSeconds() const noexcept
    {
        return NoApproachSeconds;
    }
    int GetNextWaypoint() const noexcept { return NextWaypoint; }
    int GetWaypointCount() const noexcept { return WaypointCount; }
    int GetRequiredLaps() const noexcept { return RequiredLaps; }
    int GetCompletedLaps() const noexcept { return CompletedLaps; }
    // Historical recovery count remains the number of ATTEMPTS, not
    // successes; separate audit counters make failed engine moves visible.
    int GetRecoveryCount() const noexcept { return Recoveries; }
    int GetSuccessfulRecoveryCount() const noexcept { return SuccessfulRecoveries; }
    int GetFailedRecoveryCount() const noexcept { return FailedRecoveries; }
    bool HasPendingRecovery() const noexcept { return RecoveryPending; }
    bool IsFinished() const noexcept { return CompletedLaps >= RequiredLaps; }

private:
    void ResetApproachWindow() noexcept
    {
        HasApproachReference = false;
        ApproachReferenceDistanceCm = 0.0;
        NoApproachSeconds = 0.0;
    }

    int WaypointCount;
    int RequiredLaps;
    int NextWaypoint = 0;
    int CompletedLaps = 0;
    int Recoveries = 0;
    int SuccessfulRecoveries = 0;
    int FailedRecoveries = 0;
    bool RecoveryPending = false;
    double StationarySeconds = 0.0;
    double ApproachReferenceDistanceCm = 0.0;
    double NoApproachSeconds = 0.0;
    bool HasApproachReference = false;
};
} // namespace latebrake
