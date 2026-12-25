#pragma once

#include "AI/RivalPilot.h"

#include <array>
#include <cstdint>

namespace latebrake
{
enum class RivalAuditStage : std::uint8_t
{
    Route, RoutePace, PassProposal, PitBerth, Pass, Headway, Pit, TrafficEmergency, BrakeHold,
    PassResolution, RoadEdge, RearCourtesy, Obstruction, Junction, RecoveryCorridor,
    Oncoming, LeaderBrakeWave, Yaw, Spin, Rejoin, Landing, Grid, ObservedSector, Count
};

enum class RivalAuditWithheld : std::uint8_t
{
    Legacy, PlayerMissing, PlayerEpochUnavailable, SurfaceUnqualified,
    UpstreamBrake, RouteRecoveryPriority, ProjectedLaneBlocked, PitBerthReserved, NoOptionalChange, Count
};

inline constexpr auto RivalAuditStageCount = static_cast<unsigned>(RivalAuditStage::Count);
inline constexpr auto RivalAuditWithheldCount = static_cast<unsigned>(RivalAuditWithheld::Count);
inline constexpr std::uint32_t RivalAuditBit(RivalAuditWithheld state) noexcept
{
    return std::uint32_t{1} << static_cast<unsigned>(state);
}
const char* RivalAuditStageName(RivalAuditStage source) noexcept;
const char* RivalAuditWithheldName(RivalAuditWithheld reason) noexcept;

struct RivalAuditKey final
{
    std::uint64_t Session = 0;
    std::uint64_t Placement = 0;
    bool operator==(const RivalAuditKey&) const noexcept = default;
};

struct RivalDecisionAuditFrame final
{
    RivalAuditKey Key{};
    std::uint64_t WorldFrame = 0;
    int NextGate = -1;
    std::array<PilotCommand, RivalAuditStageCount> Requested{};
    std::uint32_t WithheldMask = 0;
    double FilterCeilingRequested = 1.0;
};

struct RivalIndependentMotionFrame final
{
    RivalAuditKey Key{};
    std::uint64_t WorldFrame = 0;
    double ObservedPlanarSpeedCmS = 0.0;
    int QualifiedProbes = 0;
    bool PhysicalObservation = false;
};

struct RivalAuditStageTally final
{
    unsigned ObservedThrottleDrops = 0;
    unsigned LastingDropMilli = 0;
    unsigned FinalBrakeAuthority = 0;
    unsigned FinalSteerRequester = 0;
};

struct RivalStrategySectorReceipt final
{
    bool Valid = false;
    bool StartsAtVerifiedGate = false;
    int DestinationGate = -1;
    unsigned AcceptedCommands = 0;
    unsigned InvalidCommands = 0;
    unsigned FilterCapFrames = 0;
    unsigned MatchedResponses = 0;
    unsigned GroundedResponses = 0;
    unsigned UnavailableResponses = 0;
    unsigned MeanObservedSpeedCmS = 0;
    RivalAuditStage ThrottleSource = RivalAuditStage::Count;
    RivalAuditStage BrakeSource = RivalAuditStage::Count;
    RivalAuditStage SteerSource = RivalAuditStage::Count;
    RivalAuditWithheld LeadingWithheld = RivalAuditWithheld::Count;
    std::array<RivalAuditStageTally, RivalAuditStageCount> Stage{};
    std::array<unsigned, RivalAuditWithheldCount> Withheld{};
};

// Non-owning observation ledger. Never calls steering, engine, actor,
// timing, checkpoint or recovery APIs. Receipt fields omit world-frame,
// session, placement and identity values used internally to match data.
class RivalStrategyDecisionAudit final
{
public:
    void Reset() noexcept;
    void RecordRequest(const RivalDecisionAuditFrame& frame) noexcept;
    void ObserveLaterMotion(const RivalIndependentMotionFrame& frame) noexcept;
    RivalStrategySectorReceipt CloseVerifiedGate(int crossed, int successor,
        std::uint64_t frame, RivalAuditKey key) noexcept;

private:
    void Start(RivalAuditKey key, int nextGate, bool afterGate, std::uint64_t frame) noexcept;

    RivalAuditKey Scope{};
    int NextGate = -1;
    bool FromVerified = false;
    bool PendingPhysicalResponse = false;
    std::uint64_t LastRequest = 0;
    std::uint64_t LastPhysicalFrame = 0;
    std::uint64_t StartFrame = 0;
    std::uint64_t SumSpeed = 0;
    RivalStrategySectorReceipt Totals{};
};
} // namespace latebrake
