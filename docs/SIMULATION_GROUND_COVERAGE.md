# Simulation Inspired ground-observation telemetry

The desktop HUD's existing optional ground line can show a rolling contact
summary in Simulation Inspired mode. It uses the same qualified physical
chassis-probe reading as the instantaneous ground diagnostic. It adds no
wheel sensor, new telemetry file or hidden score/physics behavior.

An example is: SIM 4S F/P/O 68/24/8% | 93% OBS.

- F: full support, four accepted ground probes.
- P: partial support, two or three accepted ground probes.
- O: unsupported for propulsion, zero or one probe. This is not a measured
  airborne duration, suspension travel, wheel load, or road-surface label.
- OBS: share of the full four-second window covered by acceptable
  consecutive observations. F/P/O percentages are of observed time only,
  not of the missing time.

The clock is existing race elapsed time. Two compatible qualified HUD
observations can certify their interval only if the separation is no more
than 100 ms. Different support classes do not prove what happened between
them. Duplicate draws at an identical race time do not add time. A conflicting
duplicate hides that observation and cannot start another credited interval.
Pause, focus loss, stale/unavailable diagnostics, missing readiness, handling
mode changes followed by an ineligible frame, restart, and teleport do not
join observations across the interruption. Older qualified bins can only be
shown after a fresh live contact read.

The readout uses 16 completed quarter-second bins and one in-progress bin.
The current partial bin is not reported; the right edge is at most a quarter
second behind the latest eligible sample. Wait for at least one cumulative
second of sufficient evidence before displaying the rolling summary. The
ring has constant storage and reports data from only the recent window.

The feature replaces, rather than adds to, an optional row. The instantaneous
readout remains the fallback; compact/touch layouts continue using their
existing space policy. No raw telemetry, real driving performance or
certification data is logged to disk/network. The HUD sampling frequency is
not the Chaos physics rate.

## Qualification

The portable ChassisContactReadout target exercises bounded ring time,
missing/ambiguous intervals, repeated-frame idempotence, invalid clocks,
contact uncertainty, and 30/60/120/240 Hz observation schedules. The Python
source binding checks the desktop HUD policy and context resets. For an
actual Unreal qualification, compare idle/focus, pause/resume, restart, pit
recovery, and controlled transitions across dry and partial support, at
every target HUD size. No such gameplay qualification is implied by source
binding tests.
