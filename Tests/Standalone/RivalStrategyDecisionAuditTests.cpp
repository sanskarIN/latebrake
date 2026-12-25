#include "AI/RivalStrategyDecisionAudit.h"

#include <cstdlib>
#include <iostream>
#include <limits>
#include <string_view>

namespace
{
using namespace latebrake;
constexpr RivalAuditKey Scope{24, 9};
constexpr auto Stage(RivalAuditStage s) { return static_cast<unsigned>(s); }
constexpr auto Flag(RivalAuditWithheld s) { return static_cast<unsigned>(s); }

void Check(bool condition, const char* explanation)
{
    if (!condition)
    {
        std::cerr << "RivalStrategyDecisionAudit FAIL: " << explanation << '\n';
        std::exit(EXIT_FAILURE);
    }
}

RivalDecisionAuditFrame Controlled(std::uint64_t frame, int gate = 1)
{
    RivalDecisionAuditFrame sample{};
    sample.Key = Scope;
    sample.WorldFrame = frame;
    sample.NextGate = gate;
    sample.Requested.fill({1.0, 0.0, false, false});
    sample.WithheldMask = RivalAuditBit(RivalAuditWithheld::UpstreamBrake);
    for (unsigned i = Stage(RivalAuditStage::Headway); i < RivalAuditStageCount; ++i)
        sample.Requested[i].Throttle = 0.20;
    for (unsigned i = Stage(RivalAuditStage::PassResolution); i < RivalAuditStageCount; ++i)
        sample.Requested[i].Throttle = 0.70;
    for (unsigned i = Stage(RivalAuditStage::Landing); i < RivalAuditStageCount; ++i)
        sample.Requested[i].Throttle = 0.10;
    for (unsigned i = Stage(RivalAuditStage::TrafficEmergency); i < RivalAuditStageCount; ++i)
        sample.Requested[i].Brake = true;
    for (unsigned i = Stage(RivalAuditStage::Yaw); i < RivalAuditStageCount; ++i)
        sample.Requested[i].Steering = -0.38;
    sample.FilterCeilingRequested = 0.10;
    return sample;
}
}

int main()
{
    using namespace latebrake;
    {
        RivalStrategyDecisionAudit audit;
        const auto request = Controlled(10);
        audit.RecordRequest(request);
        audit.RecordRequest(request);
        audit.ObserveLaterMotion({Scope, 10, 950.0, 4, true});
        audit.ObserveLaterMotion({{Scope.Session, Scope.Placement + 1}, 11, 950.0, 4, true});
        audit.ObserveLaterMotion({Scope, 11, 710.0, 4, true});
        audit.ObserveLaterMotion({Scope, 11, 990.0, 2, true});
        const auto receipt = audit.CloseVerifiedGate(1, 2, 11, Scope);
        Check(receipt.Valid && !receipt.StartsAtVerifiedGate && receipt.AcceptedCommands == 1 &&
              receipt.FilterCapFrames == 1 && receipt.MatchedResponses == 1 &&
              receipt.MeanObservedSpeedCmS == 710U && receipt.GroundedResponses == 1,
              "only the later same-scope response is matched; duplicates and same-frame response do not count");
        Check(receipt.ThrottleSource == RivalAuditStage::Landing &&
              receipt.Stage[Stage(RivalAuditStage::Headway)].LastingDropMilli == 300 &&
              receipt.Stage[Stage(RivalAuditStage::Landing)].LastingDropMilli == 600,
              "restored throttle does not cause the earlier headway cut to be double counted");
        Check(receipt.Stage[Stage(RivalAuditStage::Headway)].ObservedThrottleDrops == 1 &&
              receipt.BrakeSource == RivalAuditStage::TrafficEmergency &&
              receipt.SteerSource == RivalAuditStage::Yaw,
              "intermediate cut count and final brake/steer provenance remain distinct");
        Check(receipt.LeadingWithheld == RivalAuditWithheld::UpstreamBrake &&
              receipt.Withheld[Flag(RivalAuditWithheld::UpstreamBrake)] == 1,
              "actual withheld flag is separately labelled");

        audit.RecordRequest(Controlled(12, 2));
        audit.ObserveLaterMotion({Scope, 14, 850.0, 2, true});
        const auto second = audit.CloseVerifiedGate(2, 3, 14, Scope);
        Check(second.Valid && second.StartsAtVerifiedGate && second.MatchedResponses == 0 &&
              second.UnavailableResponses == 1,
              "real verified sector opened; stale later physical sample is unavailable, not invented");
    }
    {
        RivalStrategyDecisionAudit audit;
        audit.RecordRequest(Controlled(30));
        auto stale = Controlled(29, 2);
        stale.Key.Placement++;
        audit.RecordRequest(stale);
        const auto bad = audit.CloseVerifiedGate(1, 1, 31, Scope);
        Check(!bad.Valid, "non-successor event cannot close a receipt");
        auto invalid = Controlled(31);
        invalid.Requested[Stage(RivalAuditStage::Grid)].Steering =
            std::numeric_limits<double>::quiet_NaN();
        audit.RecordRequest(invalid);
        const auto out = audit.CloseVerifiedGate(1, 2, 32, Scope);
        Check(out.Valid && out.AcceptedCommands == 1 && out.InvalidCommands == 1 &&
              out.UnavailableResponses == 1,
              "stale epoch does not poison valid interval; corrupt stage has no numeric causal claims");
    }
    {
        RivalStrategyDecisionAudit audit;
        auto restored = Controlled(55);
        restored.Requested.back() = restored.Requested.front();
        audit.RecordRequest(restored);
        const auto out = audit.CloseVerifiedGate(1, 2, 56, Scope);
        Check(out.Valid && out.ThrottleSource == RivalAuditStage::Count &&
              out.BrakeSource == RivalAuditStage::Count && out.SteerSource == RivalAuditStage::Count,
              "an intermediate change undone at final output is not an applied request owner");
        Check(std::string_view(RivalAuditStageName(out.ThrottleSource)) == "none" &&
              std::string_view(RivalAuditWithheldName(out.LeadingWithheld)) == "earlier-brake",
              "stable developer log tokens not display guesses");
    }
    return EXIT_SUCCESS;
}
