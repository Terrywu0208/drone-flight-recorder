# Module: core/flash_log

- **Responsibility**: the append-only circular flight log on the
  256 KB log sector: 8-byte header (generation, erase count), then
  framed records. Two-phase commit per record — body programmed
  first, CRC16 last — so a power cut leaves a whole record or an
  invalid one, never a valid-looking partial.
- **Boot scan**: sequential decode; on the first invalid position it
  checks for a clean erased tail, otherwise resynchronises byte-wise
  (records after a torn residue are recovered) and places the append
  point after the last non-erased byte. Header validation is
  plausibility-based (the fixed layout has no header magic/CRC):
  generation/erase counts must be < 100000 — beyond the sector's
  physical erase endurance, so larger values are corruption, and a
  corrupt header recycles the sector with the loss reported in the
  info struct (`recovered_dirty`), never hidden.
- **Recycling**: when the sector fills it is erased and generation
  increments; oldest data drops by design (it is a ring) and the
  recycle is counted.
- **Interface**: `flash_log_init/append/info`, an iterator for
  read-back, and the WP_LOG_PRE_COMMIT / WP_LOG_POST_COMMIT marker
  hook (contract section 6).
- **Proof**: host suite `tests/host/test_flash.c` (torn body, torn
  commit, resync, recycle, header corruption) and the in-simulator
  reset-recovery run (`make verify-recovery`).
