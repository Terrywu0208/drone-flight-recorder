# Fault injection — the PLAN 4.2 list, with venues and evidence

Every fault the design claims to survive, where it was injected, and
what the evidence is. Venues are never merged: a host-model result is
not an in-simulator result. Suite automation: `make faults`
(host Unity suite + tests/renode/faults.robot); the Robot suite also
runs inside `make ci`.

| Fault | Venue | Expected behaviour | Evidence |
|---|---|---|---|
| Sensor freeze | Renode (static property feed) | stale fault latched ≤5 s of identical reads, FAULT record logged, no hang | M2 acceptance run (fault at exactly 250 reads); faults.robot "Sensor Freeze Is Flagged Stale"; contract v0.4 ruling (a static feed IS a freeze) |
| Sensor absent / NACK | Renode (CPU platform, no BME280 registered) | SENSOR_PROBE_FAIL reason=nack, app continues degraded, no hang | M1 NACK run; faults.robot "Sensor Absent Degrades Cleanly" |
| Garbage / short reads | Host fake bus | init rejects bad chip ID; a bus dying mid-calibration fails init cleanly (no half-initialised device) | test_bme280: bad-chip-id, bus-error, partial-calib tests |
| Bus lockup / stuck SDA | Host venue by design (stock Renode has no SDA/SCL line model): bounded polls + code review | every wait bounded by I2C_POLL_LIMIT → I2C_ERR_TIMEOUT; failures counted (i2c_error_count); timeout triggers 9-pulse SCL recovery + re-init; the failed transaction is not silently retried | firmware/bsp/i2c.c (M5 added recovery + counter); NACK path itself is live-tested in the NACK row above. The recovery pulse train is implemented and reviewed, NOT simulated — no line-level model exists to simulate it against |
| Power cut during logging | Host torn-write model + Renode hook-point resets | loss ≤ the uncommitted tail; scan recovery; committed records all readable | Host: test_flash torn body/commit cases. In-sim: verify_log_recovery (123/123 scripted) + faults.robot reset-at-WP_LOG_POST_COMMIT case. Numbers per venue in docs/measurements/m5-final-numbers.md |
| Power cut during OTA | Host torn model (50-case matrix) + Renode hook-point resets | rollback or valid new image; 0 bricks | M4: 50/50 host cases land on the old image; faults.robot reset-at-WP_OTA_PRE_ERASE case; verify_boot_flow rollback phase. B3 re-ran the matrix on the staged + signed flow (cuts now land in finish()'s copy/commit phase): 50/50 land on the old image (tests/host/test_ota.c) |
| Corrupted image (bit flip, truncation) | Host-generated images, in-sim boot + over UART | CRC rejects; stays on old slot | rollback.robot (body + magic flips, in `make ci`); host bad-CRC OTA test; faults.robot bad-CRC-over-UART case (OTA_VERIFY_FAIL reason=crc) |
| Forged image (valid CRC, no valid signature) | Host + in-sim boot | signature rejects where CRC passes; stays on old slot | Host: test_ota tampered-body / wrong-key / unsigned cases all end OTA_ERR_SIG with the old image booting. In-sim: flash_image_forged_b.bin (signature stripped, CRC recomputed) → BOOT_ROLLBACK reason=bad_signature, slot A boots |
| Downgrade (validly signed old version) | Host | rejected at OTA begin and at boot validation once the floor has advanced | test_ota test_downgrade_rejected (OTA_ERR_DOWNGRADE); the floor advances only on confirm (boot_config min_version) |
| Power cut during staging write | Host (abort mid-transfer) | internal flash untouched; old image boots; a later session still completes | test_ota truncation/abort cases on the staged flow |
| Log region wraps / fills | Host (recycle test) | oldest overwritten by design; generation + erase_count advance; log_dump shows the wrap; live records never corrupted | test_flash recycle case; in-sim long-run wrap not separately staged (host venue carries this row — the recycle code path is identical, only the clock differs) |
| Task stall (logger blocked) | Renode, TEST_STALL_LOGGER build | ring fills; drop counter climbs at the sample rate; loss counted, never silent | Console run 2026-12-30: samples stuck at 102 (ring capacity), drops 248 → 298 (+50/s), records 0; faults.robot "Logger Stall Loses Samples Loudly" |

## Honesty notes

- The bus-lockup row is the weakest evidence in the table and says so:
  the timeout bound is real and exercised (via NACK), the recovery
  pulses are reviewed code, and no simulator available to this
  project can do better. On hardware this is the first row to
  re-test.
- faults.robot's composed run is subject to the same sandbox
  restarts that affected ota.robot (see docs/measurements/
  m4-ota.md); every row above also has the cited non-Robot evidence.
