# M5 — telemetry validation against real PX4 logs (2026-12-30)

Tool: `tools/telemetry_monitor/ulog_replay.py` (pyulog), applying
the firmware health layer's two anomaly rules to real flight data:
STUCK = a watched value bit-identical for ≥5.0 s (the firmware's
250-read rule restated rate-independently); GAP = an interval
> 5× the topic's median period (1 s floor). The tool's detectors
are self-tested on synthetic series (`--selftest`: stuck + gap
detected, clean series quiet).

## Logs analysed (public, real)

1. **Real quadrotor flight**, 819.7 s, 51 topics (PX4 Flight
   Review sample mirrored in the nominal-io/px4-ulog-quadrotor
   dataset, logs.px4.io family):
   - vehicle_air_data.baro_pressure_pa — 8,796 samples: **0 stuck,
     0 gaps**.
   - vehicle_gps_position lat/lon — 592 samples: **0 stuck,
     0 gaps**.
   A healthy real flight reads clean: the rules do not cry wolf on
   real sensor noise (real baro/GPS values dither exactly as the
   firmware's stale rule assumes).
2. **PX4 pyulog test sample** (bench log, AUAV_X21), 69.0 s:
   - sensor_combined.baro_alt_meter — 17,070 samples, **value 0.0
     for the entire log → 1 stuck episode spanning the whole file**.
   Correct behaviour by the rule: that stream never changes. The
   context matters — this is a bench/test log in which the baro
   field of sensor_combined is unpopulated, not a flight with a
   dead barometer. The tool reports the fact; the analyst supplies
   the context. (This is also why the firmware logs a FAULT record
   instead of acting on one: detection is mechanical, judgement is
   not.)

## PX4 SITL (live ingestion) — feasibility note

PLAN 4.3 also scoped live PX4 SITL (SIH) ingestion via pymavlink.
In this environment it was not run: PX4 SITL requires a full
PX4-Autopilot source build (multi-GB checkout, long compile,
system packages) and there is no container runtime here; the
sandbox's package manager is non-functional and RAM is shared.
That is an environment limit, not a design gap: the replay path
validates the record model and both anomaly rules against real
flight data, which is the claim M5 needs. Live SITL ingestion
remains a documented extension (the OtaSession-style transport-free
structure of the tools is deliberate: a MAVLink stream can feed the
same analyse functions without changing the rules).
