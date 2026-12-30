# M3 measurements — flash log (2026-12-30, simulated + host)

## In-simulator reset recovery (`make verify-recovery`, part of `make ci`)
Boot 1: `LOG_READY gen=1 recovered=0 erase_count=0`; ~14 s of logging
(50 records/s, `log_bytes` growing 24 B/record, WP_LOG_POST_COMMIT per
record). Then `machine Reset` (flash persists; CPU re-vectors via the
reset macro in `sim/scripts/load.resc`). Boot 2:
**`LOG_READY gen=1 recovered=123`** in the scripted run (135 in the
manual run) — every record written before the reset was recovered by
the boot scan, and logging continued.

## Host fault-injection suite (tests/host/test_flash.c, 7 tests)
- NOR semantics: program 0x0F then 0xF0 over it reads 0x00 (bits only
  clear); erase restores 0xFF and bumps the sector erase counter;
  out-of-range program returns FLASH_ERR_PARAM.
- Torn byte budget: armed at 3 bytes, an 8-byte program lands exactly
  3 bytes and returns FLASH_ERR_TORN; the arm is one-shot.
- Torn **body** (dies 5 bytes into a frame): after reboot the log
  holds the 2 prior records, `recovered_dirty` is set, the torn record
  (seq 2) is absent, and the next append (seq 3) is written past the
  residue and reads back — loss bounded to the cut record.
- Torn **commit** (dies on the 2nd CRC byte): the record is absent
  after reboot; prior records intact.
- Sector recycle: filling the sector with 76-byte frames rolls to
  generation=2, erase_count=1, recycles=1.
- Header corruption (garbage over the 8-byte header): detected by the
  plausibility bound, sector recycled, logging resumes; the loss is
  one sector's contents, reported via `recovered_dirty`.

## Cross-check: Python vs C scan rules
`tools/log_image_gen.c` builds an image with 5 sensor records, one
record torn at 9 bytes, and one FAULT record. `tools/log_dump.py`
(Python re-implementation of the scan) decodes exactly the 6 valid
records, skips exactly the 9 torn bytes (`resync_skipped_bytes=9`),
and renders sensor payloads (25.00 °C / 101325 Pa / 50.00 %RH ...).

## Notes
- All numbers simulated (Renode) or host-model; the flash semantics
  are the project's own enforced model (see flash_if module page).
- STATS now also reports `log_bytes=` (bytes of log sector in use).
