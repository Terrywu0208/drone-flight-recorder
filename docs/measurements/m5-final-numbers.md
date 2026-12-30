# M5 — the three closing numbers (all simulated, Renode 1.16.1)

Method notes included; venues split wherever two exist. These are
the numbers the resume bullets cite.

## 1. Sampling under load

- Sustained rate: **50.00 samples/s** — the STATS sample counter
  advances by exactly 50 per 1 Hz tick in every healthy run
  (M2, M3, M5 runs; virtual time).
- Sample loss in normal operation: **0 drops** across all healthy
  runs (drops occur only in the deliberate stall fault build, where
  they are the point — see fault-injection.md).
- Task jitter (period error |actual − 20000 µs|, TIM2-measured):
  **p50 = 0 µs, p99 = 1 µs** (simulated). The one large max
  (≈76.7 ms) is a first-sample phase offset between the simulator's
  two clock domains, documented with evidence in
  docs/measurements/m2-pipeline.md — it is emulator skew, not
  scheduling jitter, and it is not hidden.

## 2. Power-cut logging

- Host torn-write model: a cut at any byte of a record costs **at
  most the one in-flight record**; every committed record is
  recovered by the boot scan (test_flash torn body/commit cases;
  the torn record is absent, its neighbours intact).
- In-simulator hook-point resets: **0 committed records lost**
  (verify_log_recovery: second boot recovered all pre-reset
  records — 123/123 scripted, 135 in the manual run).
- Recovery time: logging resumes **within the same boot, before
  the first 1 Hz STATS tick** — LOG_READY is emitted during init
  and the first post-reset STATS (uptime_ms=1088) already shows
  records=50. Bound: **≤ ~1 s of virtual time** from reset to
  logging again, most of it boot itself.

## 3. OTA update interruption

- Host cut matrix: **50/50** defined cut points (5 chunkings ×
  body/header/config cut positions) end on a valid image — the old
  one, or the fully committed new one; **0 bricks**; a bad-CRC
  image never boots.
- In-simulator: confirm path (pending image promotes itself and
  persists) and rollback path (exactly 3 unconfirmed boots, then
  BOOT_ROLLBACK to the old slot) both pass as scripted scenarios
  (verify_boot_flow); the OTA transfer itself was observed end to
  end over UART. The composed ota.robot record is still pending —
  see docs/measurements/m4-ota.md for the environment note.

## Wear note

24 B/record × 50 records/s = 1.2 KB/s into a 256 KB log sector:
one full cycle ≈ 218 s ≈ 3.6 min, ≈16.5 erase cycles per
flight-hour, ≈600 flight-hours to the F7's ~10k-cycle rating at
continuous full-rate logging. Full discussion in
docs/tradeoffs.md.
