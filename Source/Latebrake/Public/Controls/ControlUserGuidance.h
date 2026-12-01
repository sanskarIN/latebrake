#pragma once

#include "Controls/ControlReadinessReview.h"
#include "Controls/ControlCalibrationWizard.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace latebrake::controls
{
enum class GuidancePriority : std::uint8_t
{
    Optional,
    Recommended,
    Required,
    Blocking
};

enum class GuidanceTopic : std::uint8_t
{
    None,
    ResolveBindingConflict,
    AddBrakeBinding,
    AddMenuBackBinding,
    CalibrateSteering,
    CalibrateTriggers,
    ConnectDevice,
    ReduceLatency,
    ImproveSafeArea,
    ReviewAccessibility,
    RunPortableTests,
    TestNativeRuntime,
    TestPackagedBuild
};

struct GuidanceItem final
{
    GuidanceTopic Topic = GuidanceTopic::None;
    GuidancePriority Priority = GuidancePriority::Optional;
    std::string_view Token{};
    bool CanResolveInSettings = true;
    bool RequiresHardware = false;
    bool RequiresNativeRuntime = false;
    bool Valid = false;
};

struct GuidancePlan final
{
    std::array<GuidanceItem, 24> Items{};
    std::size_t Count = 0;
    std::size_t Required = 0;
    std::size_t Blocking = 0;
    bool Valid = false;
};

inline void AddGuidance(GuidancePlan& plan, GuidanceItem item) noexcept
{
    if (!item.Valid || plan.Count >= plan.Items.size()) return;
    if (item.Priority == GuidancePriority::Required) ++plan.Required;
    if (item.Priority == GuidancePriority::Blocking) ++plan.Blocking;
    plan.Items[plan.Count++] = item;
}

inline GuidancePlan BuildGuidance(const ControlReadinessReport& readiness,
                                  const PersistedControlProfile& profile) noexcept
{
    GuidancePlan plan;
    if (!readiness.Valid || !profile.Valid()) return plan;
    if (readiness.Bindings.BlockingConflicts > 0)
        AddGuidance(plan, {GuidanceTopic::ResolveBindingConflict, GuidancePriority::Blocking,
            "resolve_binding_conflicts", true, false, false, true});
    if (profile.Bindings.CountAction(ControlAction::Brake) == 0)
        AddGuidance(plan, {GuidanceTopic::AddBrakeBinding, GuidancePriority::Blocking,
            "add_brake_binding", true, false, false, true});
    if (profile.Bindings.CountAction(ControlAction::MenuBack) == 0)
        AddGuidance(plan, {GuidanceTopic::AddMenuBackBinding, GuidancePriority::Blocking,
            "add_menu_back_binding", true, false, false, true});
    if (!profile.GamepadAxes.Steering.Validated &&
        profile.Bindings.CountDevice(DeviceKind::Gamepad) > 0)
        AddGuidance(plan, {GuidanceTopic::CalibrateSteering, GuidancePriority::Recommended,
            "calibrate_steering", true, true, false, true});
    if (!readiness.Evidence.PortableCompilePassed || !readiness.Evidence.PortableTestsPassed)
        AddGuidance(plan, {GuidanceTopic::RunPortableTests, GuidancePriority::Required,
            "run_portable_tests", false, false, false, true});
    if (readiness.PortableReady && !readiness.Evidence.RuntimeAdapterConnected)
        AddGuidance(plan, {GuidanceTopic::TestNativeRuntime, GuidancePriority::Required,
            "connect_native_runtime_adapter", false, true, true, true});
    if (readiness.Evidence.RuntimeAdapterConnected && !readiness.Evidence.NativeRuntimeTested)
        AddGuidance(plan, {GuidanceTopic::TestNativeRuntime, GuidancePriority::Required,
            "test_native_runtime", false, true, true, true});
    if (readiness.Evidence.NativeRuntimeTested && !readiness.Evidence.PackagedBuildTested)
        AddGuidance(plan, {GuidanceTopic::TestPackagedBuild, GuidancePriority::Required,
            "test_packaged_build", false, true, true, true});
    plan.Valid = true;
    return plan;
}

} // namespace latebrake::controls
