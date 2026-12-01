# Control and accessibility profile stack — source QA

This document describes the engine-independent control-profile work used for
source review. It is **not** evidence that Unreal Engine 5.8 input mapping,
controller hardware, Android touch, vibration, accessibility rendering or an
installed game has been qualified.

## Scope

The portable stack separates four responsibilities that were previously easy
to mix together in engine callbacks:

1. **Physical input identity** — an adapter supplies a stable nonzero numeric
   code, device kind and signal kind. Portable code does not depend on Unreal
   \`FKey\`, HID handles or operating-system APIs.
2. **Profile policy** — action bindings, conflict checks, steering/trigger
   calibration, accessibility preferences and exact revision identity.
3. **Runtime admission** — device handoff, neutral-after-focus protection,
   context gating, event sequence monotonicity and repeat timing.
4. **Presentation/accessibility state** — readable scaling, motion/vibration
   preferences, focus navigation and optional hold-to-confirm admission.

None of these layers award race results, change physics tuning, create Unreal
input mappings or persist to a SaveGame by themselves.

## Safety boundaries

- Steering, throttle and brake calibration is finite and bounded.
- Brake, throttle, handbrake and other safety-sensitive holds cannot become
  unsupported toggle bindings.
- A second device must establish a neutral witness before automatic handoff.
- Returning from OS focus loss requires a fresh neutral window before the
  previously active device can deliver held input again.
- Platform key repeat is ignored by the portable repeat policy; menu repeat
  cadence is deterministic.
- Rebinding capture starts from a neutral device state and times out.
- Conflicting physical bindings are reported and cannot pass final profile
  validation.
- Profile updates use identity and revision guards.
- Multi-profile storage cannot delete the active profile accidentally.
- Stale human driving state can be neutralized after a bounded age.
- Destructive menu actions can require a continuous hold, but the policy only
  issues a permit; it never executes a purchase or restart.
- Hidden and disabled UI items are skipped by portable focus navigation.

## Persistence contract

\`ControlProfileCodec.h\` writes one deterministic, versioned byte stream with
an exact checksum. Decode rejects:

- bad magic;
- unsupported archive versions;
- truncation or appended bytes;
- checksum mismatch;
- invalid field enums/ranges;
- invalid or conflicting bindings;
- profiles that fail the same runtime validation used before encoding.

Imported profiles are marked as imported in memory. The archive does not store
engine objects, account identity, filesystem paths or gameplay authority.

## Portable tests

The standalone C++20 suite exercises:

- action catalog and required coverage;
- digital/analog binding semantics and conflict classes;
- steering and trigger calibration boundaries plus center estimation;
- deterministic archive round-trips and corruption/version failures;
- neutral-qualified device switching, cooldown and focus restoration;
- context-gated event normalization;
- deterministic menu repeat and hold-to-confirm;
- transactional profile editing, diffing, undo/redo and profile cloning;
- 5,000 normalized steering events and hundreds of varied archive round-trips;
- rebinding capture, timeout and digital-axis polarity;
- stale human-control neutralization;
- revision-guarded multi-profile selection; and
- focus traversal that ignores hidden/disabled controls.

All targets compile as strict C++20 with warnings treated as errors on the
repository's portable matrix.

## Explicitly not verified

Portable tests cannot establish any of the following:

- actual Unreal Enhanced/Input mapping behavior;
- keyboard layout behavior on installed Windows systems;
- controller vendor/driver deadzones, trigger ranges or disconnect timing;
- Android touch routing or orientation changes;
- force-feedback/vibration behavior;
- accessibility appearance on a real display;
- menu screen-reader behavior;
- cooked Win64/Android packaging;
- race feel, latency or physical device usability.

An Unreal adapter must be reviewed separately. Until native and installed
device evidence exists, this work remains **source-only**.
