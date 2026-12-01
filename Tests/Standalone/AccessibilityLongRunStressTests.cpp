#include "Accessibility/ProfileComparison.h"
#include <string>
#include "Accessibility/AccessibilityRuntime.h"
#include "Accessibility/AnnouncementQueue.h"
#include "Accessibility/ControlProfileStore.h"
#include "Accessibility/ControlUsageJournal.h"
#include "Accessibility/InputHealth.h"
#include "Accessibility/ProfileCodec.h"
#include "AccessibilityTestSupport.h"

#include <cmath>
#include <cstdint>

using namespace latebrake::accessibility;
using namespace latebrake::accessibility::tests;

int main()
{
    ControlProfile profile = ProfileWithGamepadBindings();
    profile.readability = HighReadabilityPreset();
    profile.motion = PresetMotionComfort(MotionComfortPreset::Reduced);
    profile.assists.steering = AssistMode::Gentle;
    profile.assists.steeringStrength = 0.15;
    profile.assists.braking = AssistMode::Gentle;
    profile.assists.brakeSupport = 0.15;

    AccessibilityRuntime runtime;
    Require(runtime.Initialize(profile, 0.0), "stress runtime initialized");
    ControlUsageJournal usage;
    ControlSessionAudit externalAudit;
    SignalHealthMonitor steeringHealth;
    AccessibilityAnnouncementQueue announcements;

    constexpr int Frames = 2400;
    double time = 0.0;
    for (int frame = 0; frame < Frames; ++frame)
    {
        time += 1.0 / 120.0;
        const double phase = static_cast<double>(frame % 240) / 240.0;
        const double steering = std::sin(phase * 6.283185307179586) * 0.8;
        const double throttle = frame % 600 < 450 ? 0.85 : 0.25;
        const double brake = frame % 600 >= 450 ? 0.55 : 0.0;

        Require(runtime.ObserveSignal(RawAxis(1, steering, time, 100)),
                "stress steering signal");
        Require(runtime.ObserveSignal(RawAxis(2, throttle, time + 1e-6, 100)),
                "stress throttle signal");
        Require(runtime.ObserveSignal(RawAxis(3, brake, time + 2e-6, 100)),
                "stress brake signal");

        AssistanceObservation assist;
        assist.raceActive = true;
        assist.playerControl = true;
        assist.steeringQualified = true;
        assist.brakeQualified = brake > 0.0;
        assist.recommendedSteering = steering * 0.9;
        assist.recommendedBrakeFloor = brake > 0.0 ? 0.6 : 0.0;
        assist.recommendedThrottleCeiling = 1.0;

        const auto output = runtime.ResolveFrame({
            time + 3e-6,
            1.0 / 120.0,
            assist,
            throttle * 0.4,
            std::abs(steering) * 0.2,
            frame % 500 == 0 ? 0.8 : 0.0,
            true,
            true,
        });
        Require(output.valid, "stress frame valid");
        Require(output.command.Finite(), "stress command finite");
        Require(output.command.steering >= -1.0 &&
                output.command.steering <= 1.0, "stress steer bounded");
        Require(output.command.throttle >= 0.0 &&
                output.command.throttle <= 1.0, "stress throttle bounded");
        Require(output.command.brake >= 0.0 &&
                output.command.brake <= 1.0, "stress brake bounded");

        usage.Record({
            ControlAction::Steer,
            InputDeviceKind::Gamepad,
            time,
            std::abs(output.command.steering),
            std::abs(output.command.steering) > 0.05,
        });
        steeringHealth.Observe({
            GamepadAxis(1),
            steering,
            false,
            time,
        });
        externalAudit.Record({
            output.assistance.steeringApplied
                ? AuditEventKind::AssistanceApplied
                : AuditEventKind::SettingsChanged,
            time,
            profile.revision,
            100,
            InputDeviceKind::Gamepad,
            ControlAction::Steer,
        });

        if (frame % 400 == 0)
        {
            announcements.Push({
                "Control health checkpoint",
                AnnouncementPriority::Info,
                time,
                0.5,
                static_cast<std::uint32_t>(1000 + frame),
            });
        }
        if (frame % 800 == 799)
        {
            while (announcements.Front())
            {
                Require(announcements.Dismiss(time + 2.0, true),
                        "stress announcement force dismiss");
            }
        }
    }

    Require(usage.Size() == ControlUsageJournal::Capacity,
            "stress usage ring wrapped");
    Require(usage.TotalRecorded() == Frames, "stress usage total");
    Require(externalAudit.Size() == MaximumAuditEvents,
            "stress audit ring wrapped");
    Require(externalAudit.Sequence() == Frames, "stress audit sequence");
    Require(runtime.Audit().Size() == MaximumAuditEvents,
            "runtime audit bounded");
    Require(runtime.Audit().Sequence() > MaximumAuditEvents,
            "runtime audit sequence survives wrap");

    const auto usageSummary = usage.Summary();
    Require(usageSummary.totalEvents == ControlUsageJournal::Capacity,
            "stress usage summary bounded window");
    Require(usageSummary.actions[
        static_cast<std::size_t>(ControlAction::Steer)].samples ==
        ControlUsageJournal::Capacity, "stress steering sample window");

    const auto snapshot = EncodeProfileSnapshot(runtime.Profile());
    Require(SnapshotEnvelopeValid(snapshot), "stress profile snapshot valid");
    ControlProfile decoded;
    Require(DecodeProfileSnapshot(snapshot, decoded),
            "stress profile snapshot roundtrip");
    Require(CompareProfiles(runtime.Profile(), decoded).Equal(),
            "stress snapshot preserves profile");

    ControlProfileStore store;
    Require(store.Reset(decoded), "stress profile store initialized");
    for (int i = 1; i < 6; ++i)
    {
        auto variant = decoded;
        Require(variant.SetName("Stress " + std::to_string(i)),
                "stress variant name");
        variant.readability.hudOpacity =
            1.0 - static_cast<double>(i) * 0.05;
        variant.TouchRevision();
        Require(store.Add(variant), "stress variant stored");
    }
    Require(store.Size() == 6, "stress profile variants stored");

    // Simulate focus loss and device disconnect after a long race.
    runtime.SetFocus(false, time + 1.0);
    Require(!runtime.ResolveFrame({
        time + 1.1, 1.0 / 60.0, {}, 0.0, 0.0, 0.0, true, true
    }).valid, "stress focus loss revokes frame");
    runtime.SetFocus(true, time + 1.2);
    runtime.DisconnectDevice(100, InputDeviceKind::Gamepad, time + 1.3);
    Require(runtime.Resolver().DriverCommandFromActions().throttle == 0.0,
            "stress disconnect clears throttle");
    Require(runtime.Resolver().DriverCommandFromActions().brake == 0.0,
            "stress disconnect clears brake");
    Require(runtime.Resolver().DriverCommandFromActions().steering == 0.0,
            "stress disconnect clears steering");

    return EXIT_SUCCESS;
}
