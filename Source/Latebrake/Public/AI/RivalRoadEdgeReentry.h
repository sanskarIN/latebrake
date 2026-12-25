#pragma once

#include "AI/RivalLocalHeadway.h"

#include <cstdint>

namespace latebrake
{
enum class RoadEdgeReentryStatus
{
    Legacy, Unavailable, OutsideSupportedShoulder, Observing,
    Reentering, Settling, TrafficBlocked, TooFast, Returned, Expired
};

struct RivalRoadEdgeSample final
{
    RivalLocalHeadwaySample Traffic{};
    int GroundProbes = 0;
    bool GroundSampleLive = false;
    bool SurfaceValid = false;
    bool OffPavement = false;
    bool OptionalSteeringAllowed = false;
};

struct RivalRoadEdgeDecision final
{
    PilotCommand Command{};
    RoadEdgeReentryStatus Status = RoadEdgeReentryStatus::Unavailable;
    CircuitPoint Target{};
    double InwardOverrunCm = 0.0;
    double OutsideSeconds = 0.0;
    double SettledSeconds = 0.0;
};

// A short grounded return across the inner edge of one real starter slab.
// Not world relocation, a new driving surface, or a gate/recovery decision.
class RivalRoadEdgeReentry final
{
public:
    static constexpr double ConfirmOutsideSeconds = 0.15;
    static constexpr double ConfirmReturnSeconds = 0.20;
    static constexpr double MaximumAssistSeconds = 2.00;

    void Reset() noexcept;
    RivalRoadEdgeDecision Apply(PilotCommand command,
        const RivalRoadEdgeSample& sample) noexcept;

private:
    void ClearObservation() noexcept;

    int Gate = -1;
    std::uint64_t LastFrame = 0;
    CircuitPoint PreviousCenter{};
    CircuitPoint PreviousVelocity{};
    bool HasPrevious = false;
    bool Active = false;
    bool Retired = false;
    double Outside = 0.0;
    double Settled = 0.0;
    double Elapsed = 0.0;
};
} // namespace latebrake
