#include "AI/RivalStrategyDecisionAudit.h"

#include "Track/CircuitLayout.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace latebrake
{
namespace
{
constexpr double MinimumThrottleDelta = 0.0005;
constexpr double MinimumSteeringDelta = 0.025;
constexpr double LargestPhysicalSpeed = 20000.0;
constexpr unsigned CounterMaximum = std::numeric_limits<unsigned>::max();

void SaturatingAdd(unsigned& dst, unsigned increment = 1) noexcept
{
    dst += std::min(increment, CounterMaximum - dst);
}

bool IsSupportedCommand(PilotCommand c) noexcept
{
    return std::isfinite(c.Throttle) && c.Throttle >= -1.0 && c.Throttle <= 1.0 &&
           std::isfinite(c.Steering) && std::abs(c.Steering) <= 1.0;
}

unsigned Milli(double fraction) noexcept
{
    return static_cast<unsigned>(std::lround(
        std::clamp(fraction, 0.0, 2.0) * 1000.0));
}

template <class Value>
unsigned Dominant(unsigned count, Value getter) noexcept
{
    unsigned result = count;
    unsigned largest = 0;
    for (unsigned i = 0; i < count; ++i)
    {
        if (getter(i) > largest)
        {
            largest = getter(i);
            result = i;
        }
    }
    return result;
}
} // namespace

const char* RivalAuditStageName(RivalAuditStage source) noexcept
{
    switch (source)
    {
    case RivalAuditStage::Route: return "route";
    case RivalAuditStage::RoutePace: return "route-pace";
    case RivalAuditStage::PassProposal: return "pass-proposal";
    case RivalAuditStage::PitBerth: return "pit-berth";
    case RivalAuditStage::Pass: return "pass";
    case RivalAuditStage::Headway: return "headway";
    case RivalAuditStage::Pit: return "pit";
    case RivalAuditStage::TrafficEmergency: return "traffic";
    case RivalAuditStage::BrakeHold: return "brake-hold";
    case RivalAuditStage::PassResolution: return "pass-resolution";
    case RivalAuditStage::RoadEdge: return "road-edge";
    case RivalAuditStage::RearCourtesy: return "rear-courtesy";
    case RivalAuditStage::Obstruction: return "obstruction";
    case RivalAuditStage::Junction: return "junction";
    case RivalAuditStage::RecoveryCorridor: return "recovery-corridor";
    case RivalAuditStage::Oncoming: return "oncoming";
    case RivalAuditStage::LeaderBrakeWave: return "leader-brake-wave";
    case RivalAuditStage::Yaw: return "yaw";
    case RivalAuditStage::Spin: return "spin";
    case RivalAuditStage::Rejoin: return "rejoin";
    case RivalAuditStage::Landing: return "landing";
    case RivalAuditStage::Grid: return "grid";
    case RivalAuditStage::ObservedSector: return "observed-sector";
    case RivalAuditStage::Count: return "none";
    }
    return "none";
}

const char* RivalAuditWithheldName(RivalAuditWithheld reason) noexcept
{
    switch (reason)
    {
    case RivalAuditWithheld::Legacy: return "legacy-mode";
    case RivalAuditWithheld::PlayerMissing: return "player-unavailable";
    case RivalAuditWithheld::PlayerEpochUnavailable: return "player-epoch-unqualified";
    case RivalAuditWithheld::SurfaceUnqualified: return "surface-unqualified";
    case RivalAuditWithheld::UpstreamBrake: return "earlier-brake";
    case RivalAuditWithheld::RouteRecoveryPriority: return "route-recovery-priority";
    case RivalAuditWithheld::ProjectedLaneBlocked: return "projected-lane-blocked";
    case RivalAuditWithheld::PitBerthReserved: return "pit-berth-reserved";
    case RivalAuditWithheld::NoOptionalChange: return "no-extra-command";
    case RivalAuditWithheld::Count: return "none";
    }
    return "none";
}

void RivalStrategyDecisionAudit::Reset() noexcept
{
    Scope = {};
    NextGate = -1;
    FromVerified = PendingPhysicalResponse = false;
    LastRequest = LastPhysicalFrame = StartFrame = SumSpeed = 0;
    Totals = {};
}

void RivalStrategyDecisionAudit::Start(RivalAuditKey key, int nextGate,
    bool afterGate, std::uint64_t frame) noexcept
{
    Reset();
    Scope = key;
    NextGate = nextGate;
    FromVerified = afterGate;
    StartFrame = frame;
}

void RivalStrategyDecisionAudit::RecordRequest(const RivalDecisionAuditFrame& frame) noexcept
{
    if (!frame.WorldFrame || !IsCircuitGate(frame.NextGate) ||
        (NextGate >= 0 && (frame.WorldFrame < StartFrame || frame.WorldFrame <= LastRequest)))
        return;
    if (NextGate != frame.NextGate || Scope != frame.Key)
        Start(frame.Key, frame.NextGate, false, frame.WorldFrame);
    if (frame.WorldFrame <= LastRequest)
        return; // Duplicate callbacks do not alter denominators.

    if (PendingPhysicalResponse)
        SaturatingAdd(Totals.UnavailableResponses);
    PendingPhysicalResponse = false;
    LastRequest = frame.WorldFrame;
    constexpr std::uint32_t knownMask = (std::uint32_t{1} << RivalAuditWithheldCount) - 1U;
    if ((frame.WithheldMask & ~knownMask) != 0 ||
        !std::isfinite(frame.FilterCeilingRequested) ||
        frame.FilterCeilingRequested < 0.0 || frame.FilterCeilingRequested > 1.0 ||
        !std::all_of(frame.Requested.begin(), frame.Requested.end(), IsSupportedCommand))
    {
        SaturatingAdd(Totals.InvalidCommands);
        return;
    }

    SaturatingAdd(Totals.AcceptedCommands);
    if (frame.FilterCeilingRequested < 1.0)
        SaturatingAdd(Totals.FilterCapFrames);
    for (unsigned i = 0; i < RivalAuditWithheldCount; ++i)
        if (frame.WithheldMask & (std::uint32_t{1} << i))
            SaturatingAdd(Totals.Withheld[i]);

    unsigned brake = frame.Requested.front().Brake ? 0U : RivalAuditStageCount;
    unsigned steer = RivalAuditStageCount;
    for (unsigned i = 1; i < RivalAuditStageCount; ++i)
    {
        const auto before = frame.Requested[i - 1];
        const auto after = frame.Requested[i];
        if (before.Throttle - after.Throttle >= MinimumThrottleDelta)
            SaturatingAdd(Totals.Stage[i].ObservedThrottleDrops);
        if (std::abs(before.Steering - after.Steering) >= MinimumSteeringDelta)
            steer = i;
        if (before.Brake != after.Brake)
            brake = after.Brake ? i : RivalAuditStageCount;
    }
    if (brake < RivalAuditStageCount && frame.Requested.back().Brake)
        SaturatingAdd(Totals.Stage[brake].FinalBrakeAuthority);
    if (steer < RivalAuditStageCount &&
        std::abs(frame.Requested.front().Steering - frame.Requested.back().Steering)
            >= MinimumSteeringDelta)
        SaturatingAdd(Totals.Stage[steer].FinalSteerRequester);

    // Attribute only the net throttle band still missing from the final
    // request. Walk backwards so an intervening increase never counts an
    // old pressure cap a second time or assigns it to the later controller.
    const double initial = frame.Requested.front().Throttle;
    double cut = frame.Requested.back().Throttle;
    for (unsigned i = RivalAuditStageCount - 1; i > 0 && cut < initial; --i)
    {
        const double before = std::min(initial, frame.Requested[i - 1].Throttle);
        const double after = frame.Requested[i].Throttle;
        const double retained = before - std::max(after, cut);
        if (before > after && retained >= MinimumThrottleDelta)
        {
            SaturatingAdd(Totals.Stage[i].LastingDropMilli, Milli(retained));
            cut = before;
        }
    }
    PendingPhysicalResponse = true;
}

void RivalStrategyDecisionAudit::ObserveLaterMotion(const RivalIndependentMotionFrame& frame) noexcept
{
    if (!PendingPhysicalResponse || !frame.WorldFrame || frame.Key != Scope ||
        frame.WorldFrame <= LastRequest || frame.WorldFrame <= LastPhysicalFrame)
        return; // A same-frame or other actor epoch offers no response proof.
    PendingPhysicalResponse = false;
    LastPhysicalFrame = frame.WorldFrame;
    if (frame.WorldFrame - LastRequest != 1 || !frame.PhysicalObservation ||
        frame.QualifiedProbes < 0 || frame.QualifiedProbes > 4 ||
        !std::isfinite(frame.ObservedPlanarSpeedCmS) ||
        frame.ObservedPlanarSpeedCmS < 0.0 || frame.ObservedPlanarSpeedCmS > LargestPhysicalSpeed)
    {
        SaturatingAdd(Totals.UnavailableResponses);
        return;
    }

    if (Totals.MatchedResponses < CounterMaximum)
    {
        ++Totals.MatchedResponses;
        SumSpeed += static_cast<std::uint64_t>(std::lround(frame.ObservedPlanarSpeedCmS));
    }
    if (frame.QualifiedProbes >= 2)
        SaturatingAdd(Totals.GroundedResponses);
}

RivalStrategySectorReceipt RivalStrategyDecisionAudit::CloseVerifiedGate(
    int crossed, int successor, std::uint64_t frame, RivalAuditKey key) noexcept
{
    if (!frame || !IsCircuitGate(crossed) || successor != (crossed + 1) % CircuitGateCount ||
        (NextGate >= 0 && (frame < LastRequest || frame < StartFrame ||
                          (frame == StartFrame && FromVerified))))
        return {};

    RivalStrategySectorReceipt result{};
    if (NextGate == crossed && Scope == key && frame >= LastRequest && frame >= StartFrame)
    {
        if (PendingPhysicalResponse)
            SaturatingAdd(Totals.UnavailableResponses);
        result = Totals;
        result.Valid = result.AcceptedCommands > 0 || result.InvalidCommands > 0;
        result.StartsAtVerifiedGate = FromVerified;
        result.DestinationGate = crossed;
        if (result.MatchedResponses)
            result.MeanObservedSpeedCmS = static_cast<unsigned>(SumSpeed / result.MatchedResponses);
        result.ThrottleSource = static_cast<RivalAuditStage>(Dominant(RivalAuditStageCount,
            [&](unsigned i) { return result.Stage[i].LastingDropMilli; }));
        result.BrakeSource = static_cast<RivalAuditStage>(Dominant(RivalAuditStageCount,
            [&](unsigned i) { return result.Stage[i].FinalBrakeAuthority; }));
        result.SteerSource = static_cast<RivalAuditStage>(Dominant(RivalAuditStageCount,
            [&](unsigned i) { return result.Stage[i].FinalSteerRequester; }));
        result.LeadingWithheld = static_cast<RivalAuditWithheld>(Dominant(RivalAuditWithheldCount,
            [&](unsigned i) { return result.Withheld[i]; }));
    }
    Start(key, successor, true, frame);
    return result;
}
} // namespace latebrake
