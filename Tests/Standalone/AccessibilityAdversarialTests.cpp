#include "Accessibility/AccessibilityRuntime.h"
#include "Accessibility/ProfileCodec.h"
#include "AccessibilityTestSupport.h"

#include <array>
#include <cmath>
#include <limits>

using namespace latebrake::accessibility;
using namespace latebrake::accessibility::tests;

int main()
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();

    // Every invalid axis calibration edge must fail closed.
    std::array<AxisCalibration, 10> badAxes{};
    for (auto& axis : badAxes)
    {
        axis = {};
    }
    badAxes[0].physicalMinimum = 0.0;
    badAxes[1].physicalCenter = 2.0;
    badAxes[2].physicalMaximum = 0.0;
    badAxes[3].innerDeadzone = -0.1;
    badAxes[4].outerDeadzone = 1.0;
    badAxes[5].innerDeadzone = 0.8; badAxes[5].outerDeadzone = 0.3;
    badAxes[6].sensitivity = 0.0;
    badAxes[7].sensitivity = 5.0;
    badAxes[8].exponent = 0.1;
    badAxes[9].physicalCenter = nan;
    for (const auto& axis : badAxes)
    {
        Require(!axis.Valid(), "invalid calibration rejected");
        Require(CalibratedAxis(0.5, axis) == 0.0,
                "invalid calibration produces neutral axis");
    }

    BindingMap map;
    for (std::size_t i = 0; i < MaximumBindings; ++i)
    {
        ControlBinding binding;
        binding.action = static_cast<ControlAction>(
            1 + (i % (static_cast<std::size_t>(ControlAction::Count) - 1)));
        binding.context = i % 2 == 0 ? BindingContext::Driving : BindingContext::Menu;
        binding.signal = {
            InputDeviceKind::KeyboardMouse,
            InputSignalKind::Button,
            static_cast<std::uint16_t>(1000 + i),
            0,
        };
        Require(map.Add(binding), "unique binding admitted");
    }
    Require(map.Size() == MaximumBindings, "binding map capacity exact");
    Require(!map.Add({
        ControlAction::Nitro,
        BindingContext::Driving,
        Key(5000),
        false,
        1.0,
    }), "binding overflow rejected");

    InputDeviceTracker tracker;
    for (std::uint64_t token = 1; token <= MaximumDevices; ++token)
    {
        Require(tracker.Observe({
            token,
            token % 2 == 0 ? InputDeviceKind::Gamepad : InputDeviceKind::KeyboardMouse,
            static_cast<double>(token),
            1.0,
            true,
        }).valid, "device admitted");
    }
    Require(tracker.ConnectedCount() == MaximumDevices, "device tracker full");
    // A ninth connected device cannot evict a live connected device.
    const auto ninth = tracker.Observe({
        99,
        InputDeviceKind::Wheel,
        99.0,
        1.0,
        true,
    });
    Require(!ninth.valid, "full connected device table fails closed");
    Require(tracker.ConnectedCount() == MaximumDevices, "live devices preserved");

    ControlProfile profile = ProfileWithGamepadBindings();
    AccessibilityRuntime runtime;
    Require(runtime.Initialize(profile, 0.0), "adversarial runtime initialized");

    // Invalid signal values and time regressions must not mutate commands.
    Require(runtime.ObserveSignal(RawAxis(2, 0.8, 1.0)), "baseline throttle");
    const auto baseline = runtime.Resolver().DriverCommandFromActions().throttle;
    RawSignal bad = RawAxis(2, 0.1, 0.9);
    Require(!runtime.ObserveSignal(bad), "time regression denied");
    Require(runtime.Resolver().DriverCommandFromActions().throttle == baseline,
            "time regression state inert");
    bad = RawAxis(2, 0.1, 1.1);
    bad.value = nan;
    Require(!runtime.ObserveSignal(bad), "nan signal denied");
    Require(runtime.Resolver().DriverCommandFromActions().throttle == baseline,
            "nan state inert");
    bad = RawAxis(2, 0.1, 1.1);
    bad.deviceToken = 0;
    Require(!runtime.ObserveSignal(bad), "zero device token denied");

    AccessibilityFrameInput frame;
    frame.timestampSeconds = 1.2;
    frame.deltaSeconds = 1.0 / 60.0;
    frame.raceActive = true;
    frame.playerControl = true;
    frame.assistance.recommendedSteering = 0.0;
    frame.assistance.recommendedThrottleCeiling = 0.0;
    frame.assistance.recommendedBrakeFloor = 1.0;
    frame.assistance.steeringQualified = true;
    frame.assistance.throttleQualified = true;
    frame.assistance.brakeQualified = true;

    profile.assists.throttle = AssistMode::Moderate;
    profile.assists.throttleSmoothing = 0.5;
    profile.assists.braking = AssistMode::Moderate;
    profile.assists.brakeSupport = 0.5;
    profile.TouchRevision();
    Require(runtime.ApplyProfile(profile, 1.1), "assist profile applied");
    Require(runtime.ObserveSignal(RawAxis(2, 1.0, 1.15)), "throttle restored");

    auto resolved = runtime.ResolveFrame(frame);
    Require(resolved.valid, "adversarial assist frame valid");
    Require(resolved.command.throttle <= resolved.rawCommand.throttle,
            "assistance cannot add propulsion");
    Require(resolved.command.brake >= resolved.rawCommand.brake,
            "assistance cannot remove brake");
    Require(resolved.command.throttle >= 0.0 && resolved.command.throttle <= 1.0,
            "assisted throttle bounded");
    Require(resolved.command.brake >= 0.0 && resolved.command.brake <= 1.0,
            "assisted brake bounded");

    frame.timestampSeconds = inf;
    Require(!runtime.ResolveFrame(frame).valid, "infinite frame time rejected");
    frame.timestampSeconds = 1.3;
    frame.deltaSeconds = -0.1;
    Require(!runtime.ResolveFrame(frame).valid, "negative frame delta rejected");
    frame.deltaSeconds = 2.0;
    Require(!runtime.ResolveFrame(frame).valid, "excessive frame delta rejected");

    // Snapshot checksum must detect mutations across every major region.
    profile = ProfileWithGamepadBindings();
    auto snapshot = EncodeProfileSnapshot(profile);
    Require(SnapshotEnvelopeValid(snapshot), "baseline snapshot valid");
    {
        auto changed = snapshot;
        changed.bindings[0].code ^= 1u;
        Require(!SnapshotEnvelopeValid(changed), "binding mutation detected");
    }
    {
        auto changed = snapshot;
        changed.calibrations[0].values[0] += 0.01;
        Require(!SnapshotEnvelopeValid(changed), "calibration mutation detected");
    }
    {
        auto changed = snapshot;
        changed.preferences.motion[0] += 0.01;
        Require(!SnapshotEnvelopeValid(changed), "preference mutation detected");
    }
    {
        auto changed = snapshot;
        changed.header.revision += 1;
        Require(!SnapshotEnvelopeValid(changed), "header mutation detected");
    }

    // Audit ring remains bounded and ordered under long sessions.
    ControlSessionAudit audit;
    for (std::size_t i = 0; i < MaximumAuditEvents * 4; ++i)
    {
        Require(audit.Record({
            i % 2 == 0 ? AuditEventKind::AssistanceApplied
                       : AuditEventKind::SettingsChanged,
            static_cast<double>(i) * 0.01,
            static_cast<std::uint64_t>(i + 1),
        }), "long audit event");
    }
    Require(audit.Size() == MaximumAuditEvents, "long audit bounded");
    Require(audit.Sequence() == MaximumAuditEvents * 4, "long audit sequence complete");
    for (std::size_t i = 1; i < audit.Size(); ++i)
    {
        const auto* previous = audit.AtOldest(i - 1);
        const auto* current = audit.AtOldest(i);
        Require(previous && current, "long audit entries exist");
        Require(previous->timestampSeconds <= current->timestampSeconds,
                "long audit chronological after wrap");
    }

    return EXIT_SUCCESS;
}
