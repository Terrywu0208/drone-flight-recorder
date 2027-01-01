# Module: ota_core (+ app/ota_agent)

`firmware/core/ota_core.{h,c}` — transport-independent update
receiver. `firmware/app/ota_agent.{h,c}` — the UART wire protocol
and the FreeRTOS task that feeds it.

## Flow (staged + signed since B3)

1. `OTA_BEGIN <body_len> <crc32 hex> <version>` — ota_core picks the
   target (the non-active slot) and rejects a version below the
   anti-rollback floor immediately. It emits `WP_OTA_PRE_ERASE` and
   erases the **staging area on the SPI NOR flash** — internal flash
   is not touched yet.
2. `D<hex>` lines (≤256 body bytes each) — programmed into staging
   at increasing offsets; quartile checkpoints
   `WP_OTA_PROGRAM_25/50/75`; the agent answers `OTA_ACK <offset>`
   every 1024 bytes.
3. `OTA_END` — ota_core streams the staged body once, checking its
   CRC32 and verifying its Ed25519 signature
   (`WP_OTA_PRE_VERIFY`). Only a verified image is copied into the
   target slot (`WP_OTA_PRE_COPY` / `WP_OTA_POST_COPY`), its 32-byte
   header programmed last — the commit point of the image — and the
   slot set pending in the boot config (`WP_OTA_PRE_CONFIRM` /
   `WP_OTA_POST_CONFIRM`). Replies: `OTA_VERIFY_OK` +
   `OTA_PENDING_SET` + `OTA_DONE`, or `OTA_VERIFY_FAIL
   reason=crc|size|signature|downgrade`.

The next boot runs the pending image (the bootloader re-verifies
its signature independently); the application confirms it after its
self-check — which also raises the anti-rollback floor to its
version — or the bootloader rolls back after 3 unconfirmed boots
(see boot_config.md and the M4 guide).

The staging device is bound through the `ota_stage_t` backend
(erase/program/read): the app binds the SPI NOR driver, the host
tests bind a fake with the same NOR rules.

## Why verify before copy, and the header last

Unverified bytes never occupy a bootable slot: a forged or corrupt
transfer dies in staging, and a power cut during staging leaves
internal flash untouched. After verification, the copy phase is
protected by the old rule — everything before the header is inert,
so a slot whose body is partial has no valid header and no boot
path can select it. The power-cut matrix (host tests, 50 cases,
re-aimed at the copy/commit phase for the staged flow) cuts the
program stream at every stage — copy, header, config — and the
boot decision always lands on the old image. There is no cut that
yields a bootable partial image, because "bootable" is defined by
artifacts (header + CRC + signature, config + CRC) that are each
written atomically-last.

## Known limits (honest list)

- The signature key in this repo is a public TEST key (see
  docs/tradeoffs.md): the verification path is real, the deployed
  trust is not. Production injects a real key at manufacturing.
- During a transfer the logger keeps writing the log sector while
  ota_core programs the staging device and, briefly, the slot. On
  real STM32 flash an erase stalls the bus for ~1 s, which the
  logger would feel as latency; the simulator's flash is instant
  memory, so this interaction is documented, not measured.
- The agent ignores non-OTA lines (the UART is shared with
  telemetry) and drops overlong lines to resync on the next newline.
