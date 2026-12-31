# Simulation Inspired: transient lateral grip

LateBrake's player pawn still uses a single Chaos chassis. Its existing
friction-circle policy computes a signed frame-level resistance from measured
lateral chassis speed and same-frame service/handbrake demand. Simulation
Inspired mode now makes that resistance build over rolling distance instead
of reaching the current target instantaneously. Arcade remains the default
and retains its previous lateral-force path.

## Response and limits

- For a fixed target F and measured forward travel speed u, the stored
  fraction of the force difference decays as exp(-abs(u) dt / L), where
  L is 120 cm. The applied force is the analytical mean over the frame;
  this consumes the same measured current speed and bounded force once.
- The response blends in from 450 to 1,000 cm/s and bypasses at walking
  speeds and during deliberate handbrake slides. Approximate thresholds
  and length are gameplay tuning, not tire manufacturer data.
- Current contact and force authority always win. A drop in permissible
  force clamps the prior magnitude immediately, and the resulting force
  cannot exceed the current target or reverse sampled lateral velocity.
- Contact loss, nonqualifying frames, pause/input interruption, pit tire
  replacement, mode changes, or velocity direction changes discard the
  response state. A resumed qualifying frame starts from a fresh state.
- Longitudinal braking, direction of applied force, existing contact scale,
  drive torque and independent yaw behavior are unchanged. No forces are
  stored or re-applied to individual wheels; this is not a physical
  relaxation model fitted against real tires.

## Qualification targets

The existing LateralGripBudget portable C++20 test target includes the new
response tests. It checks a fixed-demand analytic impulse at 60/120/240 Hz,
no-contact and hitch resets, grip and brake transitions, and bounds across
mixed frame sizes and directions. Equal impulse is not a claim that UE
vehicle trajectories are cross-rate deterministic: Chaos contact, dynamic
road grip, measured body speed and per-frame controls change the demand.

In Unreal, compare Simulation Inspired against Arcade through the same dry
and slippery slalom, abrupt braking in a turn, slide and low-speed maneuver,
and contact loss/recovery. Use the same inputs, loaded circuit, frame
rates, and test vehicle; capture force/impulse and steering response rather
than inferring realism from subjective impressions alone. Editor binding
checks locate the live force path but are not gameplay proof.
