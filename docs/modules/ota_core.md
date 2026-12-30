# Module: ota_core (+ app/ota_agent)

`firmware/core/ota_core.{h,c}` — transport-independent update
receiver. `firmware/app/ota_agent.{h,c}` — the UART wire protocol
and the FreeRTOS task that feeds it.

## Flow

1. `OTA_BEGIN <body_len> <crc32 hex> <version>` — ota_core picks the
   target (the non-active slot), emits `WP_OTA_PRE_ERASE`, erases the
   slot.
2. `D<hex>` lines (≤256 body bytes each) — programmed at increasing
   offsets; quartile checkpoints `WP_OTA_PROGRAM_25/50/75`; the agent
   answers `OTA_ACK <offset>` every 1024 bytes.
3. `OTA_END` — ota_core re-reads the landed body from flash and
   checks its CRC32 against the declared value (`WP_OTA_POST_PROGRAM`
   first). Only then does it program the 32-byte image header — the
   commit point of the image — and set the slot pending in the boot
   config (`WP_OTA_PRE_CONFIRM` / `WP_OTA_POST_CONFIRM` around the
   save). Replies: `OTA_VERIFY_OK` + `OTA_PENDING_SET` + `OTA_DONE`,
   or `OTA_VERIFY_FAIL reason=crc|size`.

The next boot runs the pending image; the application confirms it
after its self-check, or the bootloader rolls back after 3
unconfirmed boots (see boot_config.md and the M4 guide).

## Why the header goes last

Everything before the header is inert: a slot whose body is partial
or CRC-mismatched has no valid header, so no boot path can ever
select it. The power-cut matrix (host tests, 50 cases) cuts the
program stream at every stage — body, header, config — and the boot
decision always lands on the old image or, once the config commit
has fully landed, the complete new one. There is no cut that yields
a bootable partial image, because "bootable" is defined by artifacts
(header + CRC, config + CRC) that are each written atomically-last.

## Known limits (honest list)

- CRC32 is integrity, not authenticity: no signature. Anyone with
  UART access can push an image. Acceptable for this project's scope;
  a production design signs images (and this layout has a reserved
  header field to grow into).
- During a transfer the logger keeps writing the log sector while
  ota_core erases/programs slot sectors. On real STM32 flash an
  erase stalls the bus for ~1 s, which the logger would feel as
  latency; the simulator's flash is instant memory, so this
  interaction is documented, not measured.
- The agent ignores non-OTA lines (the UART is shared with
  telemetry) and drops overlong lines to resync on the next newline.
