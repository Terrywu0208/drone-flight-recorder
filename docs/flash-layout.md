# Flash layout — simulated STM32F746 (1 MB, sector map per RM0410)

Updated 2026-12-29: target platform moved from STM32F407 to STM32F746 after
spike S1 (see `docs/spikes.md`). F746 1 MB flash has 8 sectors:
S0–S3 = 32 KB, S4 = 128 KB, S5–S7 = 256 KB.

Layout v2 (2027-01-01, B3): the bootloader region doubled to 64 KB to
hold the Ed25519 verifier, which moved the config pages one sector
up. Slots and the log region did not move.

| Region | Sectors | Address range | Size | Written by |
|---|---|---|---|---|
| Bootloader | 0–1 | 0x08000000 – 0x0800FFFF | 64 KB | factory/load only, never self-updated |
| Boot config A | 2 | 0x08010000 – 0x08017FFF | 32 KB | bootloader / ota_agent (ping-pong) |
| Boot config B | 3 | 0x08018000 – 0x0801FFFF | 32 KB | bootloader / ota_agent (ping-pong) |
| Slot A | 4–5 | 0x08020000 – 0x0807FFFF | 384 KB | OTA (when inactive) |
| Slot B | 6 | 0x08080000 – 0x080BFFFF | 256 KB | OTA (when inactive) |
| Log region | 7 | 0x080C0000 – 0x080FFFFF | 256 KB | flash_log only |

A second flash device exists since B3: an external SPI NOR flash
(Micron MT25Q model, 1 MiB on SPI1) used purely as the OTA staging
area — received images land there first and reach a slot only after
verification. It is not part of the boot layout; the bootloader never
reads it.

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
boot_count (1B) | confirmed flags (1B) | min_version (4B) | payload_crc (4B over all preceding)`
The valid page with the higher generation wins. A torn write fails the CRC and
loses to the older page — this is the property the host torn-write tests target.
`min_version` is the anti-rollback floor (B3): it advances to an image's
version when that image confirms, and the bootloader refuses any image
below it. (Before B3 the field was reserved/zero; the page format did
not change size.)

## Image header (first 32 bytes of each slot)
`magic (4B) | version (4B) | image_length (4B) | image_crc32 (4B over image body) |
build_id (8B) | reserved (8B)`
The bootloader verifies magic + length bounds + CRC32 + Ed25519
signature + the anti-rollback floor before every jump (B3; before B3
it was magic + CRC32 only). There is no fast path that skips
verification.

## Image body and signature (B3)
The body (everything after the header, all of it covered by
image_crc32) is: `signature (64B) | zero pad (32B) | application
binary`. The signature is Ed25519 over a 44-byte manifest —
`version | image_length | crc32_auth | sha256` — where both hashes
cover the authenticated region body[64..image_length). See
`firmware/core/image_auth.h`. build_id is informational and is
deliberately not authenticated.

## Log region
Sector-rotating append-only log. Each sector carries a sector header
(generation + erase count); records are self-framing (see `core/record`).
Wear counters per sector are exported by `tools/log_dump`.

## Image header region (amended in M2, B3)

The 32-byte image header is followed by 96 body bytes — since B3 the
first 64 are the Ed25519 signature and the remaining 32 are zero
padding (before B3 all 96 were zero padding) — so the
application vector table sits at slot_base + 128 (`IMAGE_VECTOR_OFFSET`).
Cortex-M VTOR requires >=128-byte table alignment; at +32 the table base
is silently re-based to +0. All 96 bytes are part of the CRC-covered
body (image_length includes them).
