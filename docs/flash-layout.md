# Flash layout — simulated STM32F746 (1 MB, sector map per RM0410)

Updated 2026-12-29: target platform moved from STM32F407 to STM32F746 after
spike S1 (see `docs/spikes.md`). F746 1 MB flash has 8 sectors:
S0–S3 = 32 KB, S4 = 128 KB, S5–S7 = 256 KB.

| Region | Sectors | Address range | Size | Written by |
|---|---|---|---|---|
| Bootloader | 0 | 0x08000000 – 0x08007FFF | 32 KB | factory/load only, never self-updated |
| Boot config A | 1 | 0x08008000 – 0x0800FFFF | 32 KB | bootloader / ota_agent (ping-pong) |
| Boot config B | 2 | 0x08010000 – 0x08017FFF | 32 KB | bootloader / ota_agent (ping-pong) |
| Reserved | 3 | 0x08018000 – 0x0801FFFF | 32 KB | unused in trial; spare config/recovery space |
| Slot A | 4–5 | 0x08020000 – 0x0807FFFF | 384 KB | OTA (when inactive) |
| Slot B | 6 | 0x08080000 – 0x080BFFFF | 256 KB | OTA (when inactive) |
| Log region | 7 | 0x080C0000 – 0x080FFFFF | 256 KB | flash_log only |

Rules:
- Physical slots are unequal on this sector map (384 KB vs 256 KB). The
  **usable image size is capped at 256 KB** (the smaller slot) so one linker
  layout serves both slots; only the base address differs
  (`app_slotA.ld` / `app_slotB.ld`). Slot A's tail 128 KB is never used.
- The log region never shares a sector with code or config: a log-sector
  erase can never endanger an image, and an OTA erase can never touch the
  log. At ~32 B/record and a 50 Hz target rate the 256 KB region holds
  roughly 160 s of flight records — ample for the simulated fault runs,
  which is what the region is sized for.
- Config lives in its own two sectors so a config erase never waits on, or
  risks, code sectors.
- On the Renode F746 platform the flash is plain `MappedMemory` (RAM-like);
  erase granularity and program semantics above are enforced by the
  `flash_if` simulation backend, not by the platform. See
  `docs/fault-injection.md`.

## Boot config page format (each of A/B)
`magic (4B) | generation (4B, monotonic) | active_slot (1B) | pending_slot (1B) |
boot_count (1B) | confirmed flags (1B) | reserved (4B) | payload_crc (4B over all preceding)`
The valid page with the higher generation wins. A torn write fails the CRC and
loses to the older page — this is the property the host torn-write tests target.

## Image header (first 32 bytes of each slot)
`magic (4B) | version (4B) | image_length (4B) | image_crc32 (4B over image body) |
build_id (8B) | reserved (8B)`
The bootloader verifies magic + length bounds + CRC32 before every jump to a
pending (unconfirmed) image, and on first boot of a confirmed image may skip
the full CRC (fast path is a documented tradeoff, see `docs/tradeoffs.md`).

## Log region
Sector-rotating append-only log. Each sector carries a sector header
(generation + erase count); records are self-framing (see `core/record`).
Wear counters per sector are exported by `tools/log_dump`.

## Image header region (amended in M2)

The 32-byte image header is followed by 96 zero pad bytes, so the
application vector table sits at slot_base + 128 (`IMAGE_VECTOR_OFFSET`).
Cortex-M VTOR requires >=128-byte table alignment; at +32 the table base
is silently re-based to +0. The pad bytes are part of the CRC-covered
body (image_length includes them).
