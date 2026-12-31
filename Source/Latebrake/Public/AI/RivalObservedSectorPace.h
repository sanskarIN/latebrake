#pragma once

#include "AI/RivalPilot.h"
#include "AI/RivalSectorPaceHistory.h"

namespace latebrake
{
enum class ObservedSectorPhase
{
    Legacy, Unavailable, Busy, InsufficientHistory, Clear, Confirming, Metering, Handback
};

struct RivalMeasuredSectorLimit final
{
    bool Available = false;
    unsigned AnchorIndex = 0;
    double AheadCm = 0.0;
    double AdvisorySpeedCmS = 0.0;
    double ThrottleCeiling = 1.0;
};

RivalMeasuredSectorLimit PlanMeasuredSectorPace(const RivalSectorPaceProfile& profile,
    const RivalSectorMotion& motion, double safeDeceleration) noexcept;

struct RivalObservedSectorDecision final
{
    PilotCommand Command{};
    ObservedSectorPhase Phase = ObservedSectorPhase::Unavailable;
    RivalMeasuredSectorLimit Limit{};
    double PositiveThrottleCeiling = 1.0;
};

// Optional reduction derived only from repeatable, clean previous visits.
// It cannot request new throttle, braking, steering, placement or credit.
class RivalObservedSectorPace final
{
public:
    static constexpr double ConfirmOverrunSeconds = 0.10;
    static constexpr double StableClearSeconds = 0.14;

    void Reset() noexcept;
    void OnVerifiedBoundary(const RivalVerifiedSectorBoundary& boundary) noexcept;
    RivalObservedSectorDecision Apply(PilotCommand incoming, const RivalSectorPaceFrame& frame) noexcept;

    RivalSectorPaceProfile Profile(int sector) const noexcept { return Evidence.Profile(sector); }

private:
    void ClearMeter() noexcept;
    RivalSectorPaceHistory Evidence;
    RivalSectorPaceEpoch ActiveEpoch{};
    int ActiveSector = -1;
    unsigned ActiveAnchor = 0;
    bool HasCap = false;
    double Overrun = 0.0;
    double ClearSeconds = 0.0;
    double Cap = 1.0;
};
} // namespace latebrake
