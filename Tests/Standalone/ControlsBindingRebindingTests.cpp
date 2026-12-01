#include "Controls/ControlRebindingSession.h"
#include "Controls/ControlBindingAnalytics.h"
#include "Controls/ControlErgonomicsReview.h"
#include <cstdlib>
#include <iostream>
#include <string>

using namespace latebrake::controls;

static void Check(bool ok, const char* message)
{
    if (!ok)
    {
        std::cerr << "ControlsBindingRebinding FAIL: " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

static void DefaultProfilesAreCoherent()
{
    const auto keyboard = DefaultKeyboardProfile();
    const auto gamepad = DefaultGamepadProfile();
    const auto ka = keyboard.Audit();
    const auto ga = gamepad.Audit();
    Check(ka.Valid && ka.HasDrivingSet && ka.HasMenuSet && ka.CrossActionConflicts == 0,
          "keyboard default covers driving and menu layers without conflicts");
    Check(ga.Valid && ga.HasDrivingSet && ga.HasMenuSet && ga.CrossActionConflicts == 0,
          "gamepad default covers driving and menu layers without conflicts");
    Check(AuditKeyboardProfile(keyboard), "keyboard-specific audit passes");
    Check(AuditGamepadProfile(gamepad).Valid, "gamepad-specific audit passes");
    const auto analytics = AnalyzeBindings(gamepad);
    Check(analytics.Valid && analytics.RequiredCoverageRatio == 1.0 &&
          analytics.BlockingConflicts == 0,
          "required action coverage is complete");
}

static void LayerAwareConflicts()
{
    auto profile = DefaultGamepadProfile();
    ActionBinding sameDriving = Digital(ControlAction::Horn, GamepadButton(0));
    Check(BindingConflict(*profile.At(*profile.Find(ControlAction::Nitro, true)), sameDriving),
          "same physical control in same driving layer conflicts");
    ActionBinding menuReuse = Digital(ControlAction::MenuActivate, GamepadButton(0), true,
                                      BindingLayer::Menu);
    Check(!BindingConflict(*profile.At(*profile.Find(ControlAction::Nitro, true)), menuReuse),
          "same button may be reused across non-overlapping driving/menu layers");
    ActionBinding globalReuse = Digital(ControlAction::Pause, GamepadButton(0), true,
                                        BindingLayer::Global);
    Check(BindingConflict(*profile.At(*profile.Find(ControlAction::Nitro, true)), globalReuse),
          "global binding shadows driving layer and blocks conflict");

    auto conflictProfile = profile;
    Check(conflictProfile.Add(sameDriving), "deliberately conflicting binding added for audit");
    const auto conflicts = AnalyzeConflicts(conflictProfile);
    Check(conflicts.Valid && conflicts.Count >= 1 && conflicts.Recoverable >= 1,
          "conflict report detects cross-action reuse");
}

static void RebindingTransactionAndRollback()
{
    auto profile = DefaultGamepadProfile();
    const auto originalRevision = profile.Revision();
    RebindingSession session;
    RebindRequest request;
    request.Action = ControlAction::Handbrake;
    request.Layer = BindingLayer::Driving;
    request.RequiredDevice = DeviceKind::Gamepad;
    Check(session.Begin(profile, request, 1.0), "rebind session starts from audited profile");

    DeviceId pad{DeviceKind::Gamepad, 101, 1};
    InputSample sample{pad, GamepadButton(0), InputEdge::Pressed, 1.0, 1.2, 1, true};
    Check(session.Observe(sample), "candidate capture observes pressed button");
    Check(session.State() == RebindState::AwaitingConflictDecision &&
          session.Fault() == CaptureFault::Conflict,
          "capture exposes existing driving conflict rather than applying silently");
    Check(session.ChooseResolution(ConflictResolutionMode::RemoveExisting),
          "explicit remove-existing conflict decision creates preview");
    Check(session.State() == RebindState::Previewing && session.Preview().Valid,
          "preview is explicit before mutation");
    Check(session.Commit(), "explicit preview commits atomically");
    Check(session.State() == RebindState::Committed &&
          session.Working().Find(ControlAction::Handbrake, GamepadButton(0)).has_value(),
          "committed profile receives captured control");
    Check(!session.Working().Find(ControlAction::Nitro, GamepadButton(0)).has_value(),
          "conflicting non-required Nitro binding is removed");
    Check(profile.Revision() == originalRevision,
          "source profile is unchanged by rebind transaction");

    RebindingSession cancel;
    RebindRequest brake;
    brake.Action = ControlAction::Brake;
    brake.Axis = AxisSemantic::Trigger;
    brake.RequiredDevice = DeviceKind::Gamepad;
    Check(cancel.Begin(profile, brake, 2.0), "second session starts");
    InputSample axis{pad, GamepadAxis(4, 1), InputEdge::Analog, 0.8, 2.1, 2, true};
    Check(cancel.Observe(axis), "analog candidate captured above threshold");
    cancel.Cancel();
    Check(cancel.State() == RebindState::Cancelled &&
          cancel.Working().Revision() == profile.Revision(),
          "cancel restores original profile exactly");
}

static void ReservedAndRequiredProtection()
{
    auto profile = DefaultKeyboardProfile();
    ActionBinding reserved = Digital(ControlAction::Horn, Key(0));
    const auto reservedOutcome = ApplyCandidate(profile, reserved, ConflictResolutionMode::Reject);
    Check(reservedOutcome.Disposition == RebindDisposition::RejectedReserved,
          "reserved system controls are rejected before profile mutation");

    ActionBinding pauseReplacement = Digital(ControlAction::Horn, Key(80));
    const auto plan = PlanResolution(profile, pauseReplacement,
                                     ConflictResolutionMode::RemoveExisting);
    Check(!plan.Valid && !plan.PreservesRequiredActions,
          "removing the only required Pause binding is refused");
}

static void ErgonomicsAndFallbackAnalysis()
{
    PersistedControlProfile persisted = BuildDefaultPersistedProfile();
    Check(persisted.Valid(), "persisted default profile valid");
    auto review = ReviewErgonomics(persisted);
    Check(review.Valid && review.OverallScore > 0.5 && review.BrakeThrottleSeparated,
          "default profile has bounded ergonomic complexity");

    auto withKeyboardBrake = persisted.Bindings;
    Check(withKeyboardBrake.Add(Digital(ControlAction::Brake, Key(83), false)),
          "cross-device brake fallback can be added");
    const auto analytics = AnalyzeBindings(withKeyboardBrake);
    Check(analytics.Valid && HasCrossDeviceFallback(analytics, ControlAction::Brake),
          "analytics recognizes cross-device safety fallback");
}

int main()
{
    DefaultProfilesAreCoherent();
    LayerAwareConflicts();
    RebindingTransactionAndRollback();
    ReservedAndRequiredProtection();
    ErgonomicsAndFallbackAnalysis();
    std::cout << "ControlsBindingRebinding OK\n";
}
