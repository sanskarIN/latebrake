#pragma once

#include "Controls/ControlBindingAnalytics.h"
#include "Controls/ControlDeviceHealth.h"
#include "Controls/ControlProfilePersistence.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace latebrake::controls
{
inline constexpr std::size_t FailoverRequiredActionCapacity = 12;

struct DeviceActionCoverage final
{
    DeviceKind Device = DeviceKind::Unknown;
    std::array<bool, static_cast<std::size_t>(ControlAction::Count)> Actions{};
    std::size_t EnabledBindings = 0;
    std::size_t PrimaryBindings = 0;
    std::size_t DrivingActions = 0;
    std::size_t MenuActions = 0;
    bool HasSteering = false;
    bool HasThrottle = false;
    bool HasBrake = false;
    bool HasPause = false;
    bool HasMenuActivate = false;
    bool HasMenuBack = false;
    bool CompleteDrivingSet = false;
    bool CompleteMenuSet = false;
    bool Valid = false;
};

inline DeviceActionCoverage ReviewDeviceActionCoverage(const ControlBindingProfile& profile,
                                                       DeviceKind device) noexcept
{
    DeviceActionCoverage coverage;
    coverage.Device = device;
    const auto audit = profile.Audit();
    if (!audit.Valid || device == DeviceKind::Unknown) return coverage;
    for (std::size_t i = 0; i < profile.Size(); ++i)
    {
        const auto* binding = profile.At(i);
        if (!binding || !binding->Valid() || !binding->Enabled ||
            binding->Control.Device != device)
            continue;
        ++coverage.EnabledBindings;
        coverage.PrimaryBindings += binding->Primary ? 1u : 0u;
        coverage.Actions[static_cast<std::size_t>(binding->Action)] = true;
        switch (DefaultLayer(binding->Action))
        {
        case BindingLayer::Driving: ++coverage.DrivingActions; break;
        case BindingLayer::Menu:
        case BindingLayer::Garage:
        case BindingLayer::Replay: ++coverage.MenuActions; break;
        case BindingLayer::Global: break;
        }
    }
    const auto has = [&](ControlAction action) noexcept
    {
        return coverage.Actions[static_cast<std::size_t>(action)];
    };
    coverage.HasSteering = has(ControlAction::Steer);
    coverage.HasThrottle = has(ControlAction::Throttle);
    coverage.HasBrake = has(ControlAction::Brake);
    coverage.HasPause = has(ControlAction::Pause);
    coverage.HasMenuActivate = has(ControlAction::MenuActivate);
    coverage.HasMenuBack = has(ControlAction::MenuBack);
    coverage.CompleteDrivingSet = coverage.HasSteering && coverage.HasThrottle &&
                                  coverage.HasBrake && coverage.HasPause;
    coverage.CompleteMenuSet = coverage.HasMenuActivate && coverage.HasMenuBack;
    coverage.Valid = coverage.EnabledBindings > 0;
    return coverage;
}

struct FailoverPolicy final
{
    bool RequireCompleteDrivingSet = true;
    bool RequireMenuRecovery = true;
    bool PreferPrimaryDevice = true;
    bool PreferCurrentActiveDevice = true;
    bool AllowDegradedDevice = true;
    bool AllowAccessibilityController = true;
    double HealthyScore = 1.0;
    double DegradedScore = 0.65;
    double UnreliableScore = 0.15;
    double PrimaryBonus = 0.15;
    double ActiveBonus = 0.10;
    double AccessibilityBonus = 0.05;

    [[nodiscard]] bool Valid() const noexcept
    {
        return Finite(HealthyScore) && HealthyScore > 0.0 && HealthyScore <= 2.0 &&
               Finite(DegradedScore) && DegradedScore >= 0.0 && DegradedScore <= HealthyScore &&
               Finite(UnreliableScore) && UnreliableScore >= 0.0 &&
               UnreliableScore <= DegradedScore && Finite(PrimaryBonus) && PrimaryBonus >= 0.0 &&
               PrimaryBonus <= 1.0 && Finite(ActiveBonus) && ActiveBonus >= 0.0 &&
               ActiveBonus <= 1.0 && Finite(AccessibilityBonus) && AccessibilityBonus >= 0.0 &&
               AccessibilityBonus <= 1.0;
    }
};

struct FailoverCandidate final
{
    DeviceId Device{};
    DeviceHealthStatus Health = DeviceHealthStatus::Unknown;
    DeviceActionCoverage Coverage{};
    double Score = 0.0;
    bool IsPrimary = false;
    bool IsActive = false;
    bool Connected = false;
    bool DrivingEligible = false;
    bool MenuEligible = false;
    bool Recommended = false;
    bool Valid = false;
};

struct ControlFailoverPlan final
{
    std::array<FailoverCandidate, MaximumDevices> Candidates{};
    std::size_t CandidateCount = 0;
    std::size_t DrivingEligibleCount = 0;
    std::size_t MenuEligibleCount = 0;
    DeviceId CurrentPrimary{};
    DeviceId CurrentActive{};
    DeviceId Recommended{};
    DeviceId DrivingFallback{};
    DeviceId MenuFallback{};
    std::uint64_t SessionRevision = 0;
    bool PrimaryHealthy = false;
    bool ActiveHealthy = false;
    bool HasDisconnectedDevice = false;
    bool CanContinueDriving = false;
    bool CanRecoverMenus = false;
    bool RequiresNeutralWitness = false;
    bool ChangesBindings = false;
    bool IssuesEngineCommand = false;
    bool Valid = false;
};

inline double DeviceHealthScore(DeviceHealthStatus status,
                                FailoverPolicy policy) noexcept
{
    switch (status)
    {
    case DeviceHealthStatus::Healthy: return policy.HealthyScore;
    case DeviceHealthStatus::Degraded: return policy.DegradedScore;
    case DeviceHealthStatus::Unreliable: return policy.UnreliableScore;
    case DeviceHealthStatus::Disconnected:
    case DeviceHealthStatus::Unknown: return 0.0;
    }
    return 0.0;
}

inline ControlFailoverPlan BuildControlFailoverPlan(const PersistedControlProfile& profile,
                                                     const DeviceSession& session,
                                                     double nowSeconds,
                                                     FailoverPolicy policy = {}) noexcept
{
    ControlFailoverPlan plan;
    if (!profile.Valid() || !policy.Valid() || !Finite(nowSeconds) || nowSeconds < 0.0)
        return plan;
    plan.CurrentPrimary = session.Primary();
    plan.CurrentActive = session.Active();
    plan.SessionRevision = session.Revision();
    double bestScore = -1.0;
    double bestDriving = -1.0;
    double bestMenu = -1.0;
    for (std::size_t i = 0; i < session.Size(); ++i)
    {
        const auto* activity = session.At(i);
        if (!activity || !activity->Valid) return {};
        if (plan.CandidateCount >= plan.Candidates.size()) return {};
        auto& candidate = plan.Candidates[plan.CandidateCount++];
        const auto health = ReviewDeviceHealth(*activity, nullptr, nowSeconds);
        if (!health.Valid) return {};
        candidate.Device = activity->Id;
        candidate.Health = health.Status;
        candidate.Coverage = ReviewDeviceActionCoverage(profile.Bindings, activity->Id.Kind);
        candidate.IsPrimary = candidate.Device == plan.CurrentPrimary;
        candidate.IsActive = candidate.Device == plan.CurrentActive;
        candidate.Connected = activity->State == DeviceConnectionState::Connected;
        plan.HasDisconnectedDevice |= activity->State == DeviceConnectionState::Disconnected;
        const bool healthAllowed = health.Status == DeviceHealthStatus::Healthy ||
            (policy.AllowDegradedDevice && health.Status == DeviceHealthStatus::Degraded);
        const bool accessibilityAllowed = policy.AllowAccessibilityController ||
            activity->Id.Kind != DeviceKind::AccessibilityController;
        candidate.DrivingEligible = candidate.Connected && healthAllowed && accessibilityAllowed &&
            candidate.Coverage.Valid &&
            (!policy.RequireCompleteDrivingSet || candidate.Coverage.CompleteDrivingSet);
        candidate.MenuEligible = candidate.Connected && healthAllowed && accessibilityAllowed &&
            candidate.Coverage.Valid &&
            (!policy.RequireMenuRecovery || candidate.Coverage.CompleteMenuSet);
        candidate.Score = candidate.Connected ? DeviceHealthScore(health.Status, policy) : 0.0;
        candidate.Score += candidate.Coverage.CompleteDrivingSet ? 0.35 : 0.0;
        candidate.Score += candidate.Coverage.CompleteMenuSet ? 0.20 : 0.0;
        if (policy.PreferPrimaryDevice && candidate.IsPrimary) candidate.Score += policy.PrimaryBonus;
        if (policy.PreferCurrentActiveDevice && candidate.IsActive) candidate.Score += policy.ActiveBonus;
        if (activity->Id.Kind == DeviceKind::AccessibilityController)
            candidate.Score += policy.AccessibilityBonus;
        if (!candidate.Connected || !accessibilityAllowed) candidate.Score = 0.0;
        candidate.Valid = candidate.Coverage.Valid || candidate.Connected;
        if (!candidate.Valid) return {};
        if (candidate.IsPrimary && health.Status == DeviceHealthStatus::Healthy)
            plan.PrimaryHealthy = true;
        if (candidate.IsActive && health.Status == DeviceHealthStatus::Healthy)
            plan.ActiveHealthy = true;
        if (candidate.Connected && candidate.Score > bestScore)
        {
            bestScore = candidate.Score;
            plan.Recommended = candidate.Device;
        }
        if (candidate.DrivingEligible)
        {
            ++plan.DrivingEligibleCount;
            if (candidate.Score > bestDriving)
            {
                bestDriving = candidate.Score;
                plan.DrivingFallback = candidate.Device;
            }
        }
        if (candidate.MenuEligible)
        {
            ++plan.MenuEligibleCount;
            if (candidate.Score > bestMenu)
            {
                bestMenu = candidate.Score;
                plan.MenuFallback = candidate.Device;
            }
        }
    }
    plan.CanContinueDriving = plan.DrivingFallback.Valid();
    plan.CanRecoverMenus = plan.MenuFallback.Valid();
    plan.RequiresNeutralWitness = plan.CanContinueDriving &&
        (plan.HasDisconnectedDevice || !plan.ActiveHealthy ||
         plan.DrivingFallback != plan.CurrentActive);
    plan.ChangesBindings = false;
    plan.IssuesEngineCommand = false;
    for (std::size_t i = 0; i < plan.CandidateCount; ++i)
        plan.Candidates[i].Recommended = plan.Candidates[i].Device == plan.Recommended;
    plan.Valid = plan.CandidateCount == session.Size() && plan.SessionRevision != 0 &&
                 !plan.ChangesBindings && !plan.IssuesEngineCommand;
    return plan;
}

inline const FailoverCandidate* FindFailoverCandidate(const ControlFailoverPlan& plan,
                                                      DeviceId device) noexcept
{
    if (!plan.Valid || !device.Valid()) return nullptr;
    for (std::size_t i = 0; i < plan.CandidateCount; ++i)
        if (plan.Candidates[i].Device == device) return &plan.Candidates[i];
    return nullptr;
}

inline bool FailoverPlanPreservesAuthority(const ControlFailoverPlan& plan) noexcept
{
    return plan.Valid && !plan.ChangesBindings && !plan.IssuesEngineCommand;
}

} // namespace latebrake::controls
