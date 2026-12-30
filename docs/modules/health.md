# Module: health (+ jitter)

- **Responsibility**: decide whether the sensor data stream is alive.
  Two fault classes: STALE (reads succeed but raw values stop changing
  for 250 consecutive reads = 5 s at 50 Hz) and NO_DATA (25 consecutive
  bus errors). Faults latch, count episodes, and clear on recovery
  (a differing read / a successful read).
- **Interface**: `health_sensor_feed(ok, raw_key)` per read attempt;
  `health_fault()` for the current state. Pure logic, no RTOS or
  hardware headers — fully host-tested (`tests/host/test_health_jitter.c`).
- **jitter**: fixed-storage sample store with nearest-rank percentiles,
  used for the sensor task's period error (see the M2 measurements for
  why period error, not phase).
- **Faults it owns**: fault #1 (sensor freeze) end-to-end — detection
  here, announcement in the health task, a FAULT record in the log.
