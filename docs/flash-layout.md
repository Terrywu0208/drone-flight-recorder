# Flash layout — simulated STM32F407 (1 MB, sector map per RM0090)

| Region | Sectors | Address range | Size | Written by |
|---|---|---|---|---|
| Bootloader | 0–1 | 0x08000000 – 0x08007FFF | 32 KB | factory/load only, never self-updated |
| Boot config A | 2 | 0x08008000 – 0x0800BFFF | 16 KB | bootloader / ota_agent (ping-pong) |
| Boot config B | 3 | 0x0800C000 – 0x0800FFFF | 16 KB | bootloader / ota_agent (ping-pong) |
| Reserved | 4 | 0x08010000 – 0x0801FFFF | 64 KB | unused in trial; reserved for a future recovery image |
| Slot A | 5–6 | 0x08020000 – 0x0805FFFF | 256 KB | OTA (when inactive) |
| Slot B | 7–8 | 0x08060000 – 0x0809FFFF | 256 KB | OTA (when inactive) |
| Log region | 9–11 | 0x080A0000 – 0x080FFFFF | 384 KB | flash_log only |

Rules:
- Slots are equal-sized so one linker layout serves both (base address is the
  only difference: `app_slotA.ld` / `app_slotB.ld`).
- The log region never shares a sector with code or config: a log-sector erase
  can never endanger an image, and an OTA erase can never touch the log.
- Config lives in its own two sectors so a config erase never waits on, or
  risks, code sectors.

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
