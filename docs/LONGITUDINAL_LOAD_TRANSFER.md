# Simulation Inspired: longitudinal axle-load allowance

The ordinary player motor and the separate nitro/draft forces previously
shared the whole-chassis contact scale but made no reconciled demand on
the same lateral traction budget. In Simulation Inspired handling, LateBrake
now spends the remaining longitudinal grip on the total of these requests,
using the existing portable combined-force cap. Arcade keeps its previous
control and force path.

## What the estimator measures

The pawn samples the measured world-space planar velocity and the current
forward heading. With four qualified ground probes and valid continuous
samples, it projects world delta-v onto the normalized midpoint heading.
Changing the heading without any change in world velocity therefore does
not measure as braking. This is not derived from throttle, speed targets,
or an acceleration HUD value. The acceleration estimate follows a causal,
frame-time-aware exponential response.

A simple load-transfer approximation uses 48 cm for the center-of-mass
height and 244 cm for the front/rear probe spacing. It offsets front
load by -acceleration * height / (gravity * wheelbase), and the rear
receives the complement. Neither these tuning values nor the 50/50 static
split are calibrated to a real vehicle. The measured acceleration is
decoupled from the axle estimator, but the resulting motor response on an
actual circuit still depends on the dynamic Chaos body and tire-like forces.
The inferred load is not a new suspension or contact detection system.

The predicted rear allowance is at most the existing contact scale. A
negative signed acceleration can move load forward and reduce rear motor
force; positive acceleration can recover full pre-existing authority
without adding grip. This works in either travel direction: longitudinal
acceleration is signed on the chassis axis, not the speedometer. The
same-frame lateral force after contact scaling consumes one combined
friction-circle budget. Always apply the same factor to the base motor,
nitro and draft to prevent a separate bonus path from avoiding the cap.
Service brake, engine braking, ride height and yaw torque are not rewritten.

Two- and three-probe frames preserve their existing whole-chassis scale
and do not claim axle-load evidence. Losing contact, a hitch, an invalid
sample, a large heading change, or an impulse clears or rebases the
estimate. First recontact uses existing contact and combined grip only;
no simulated contact or inferred load can increase the earlier ceiling.

## Reproducible qualification

The existing TractionLimitedPropulsion portable C++20 test target includes
the new fixed-acceleration endpoint reference for 60, 120 and 240 Hz, a
heading-only control, pathological sample tests, and a joint axle-plus-
lateral demand check. Source bindings separately locate the real player
force callsites and preserved Arcade behavior.

Unreal validation should compare dry and low-grip corner exits, brake-to-
throttle transition, reverse recovery and sudden contact loss against Arcade
and against the prior Simulation Inspired mode. Capture speed, gating,
input traces, actual applied longitudinal/lateral forces, and frame rates.
The fixed-target portable result is not measured in-game response,
hardware performance, or evidence of repeatable full-race trajectories.
