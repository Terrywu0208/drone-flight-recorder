# UART protocol — sentinels, stage markers, progress markers

Shared contract with P3. One event per line, plain ASCII, `\n`-terminated.
Marker names are stable: renaming one is a contract change and is announced
to P3 (via central chat) before it lands.

## Stage markers — `[STAGE] <NAME> [key=value ...]`

Boot / bootloader:
- `[STAGE] BOOT_START build=<git-short>` — first line after any reset
- `[STAGE] BOOT_CONFIG gen=<n> active=<A|B> pending=<none|A|B> boot_count=<n> min_version=<packed>`
  — `min_version` is the anti-rollback floor (B3, contract v0.7)
- `[STAGE] BOOT_JUMP slot=<A|B>`
- `[STAGE] BOOT_ROLLBACK from=<A|B> to=<A|B> reason=<unconfirmed|bad_crc|bad_header|bad_signature|downgrade>`
  — emitted whenever the boot target (pending or active) fails validation
  and the other slot is booted instead; `BOOT_RECOVERY_UART` means no
  slot held a valid image. (Semantics clarified 2026-12-29; reasons
  `bad_signature` and `downgrade` added in B3, contract v0.7.)
- `[STAGE] BOOT_RECOVERY_UART` — no valid slot; recovery console open (a brick
  would be: this line never followed by a successful OTA — tests assert on it)

Application:
- `[STAGE] APP_START slot=<A|B> version=<x.y.z>`
- `[STAGE] SENSOR_PROBE_OK id=0x60` / `[STAGE] SENSOR_PROBE_FAIL reason=<nack|bad_id>`
- `[STAGE] RTOS_START tasks=5 tick_hz=1000` — scheduler about to start, tasks created (4 tasks at M2; the OTA agent task made it 5 in M4)
- `[STAGE] SAMPLE_LOOP_START rate_hz=<n>`
- `[STAGE] LOG_READY gen=<g> recovered=<n> erase_count=<e>` — flash_log scan done (live since M3)
- `[STAGE] STAGE_READY jedec=<6 hex digits> capacity=<bytes>` / `[STAGE] STAGE_FAIL reason=nor_probe`
  — SPI NOR staging device probed and bound for OTA (B3, contract v0.7)
- `[STAGE] IMAGE_CONFIRMED slot=<A|B>` — new image marked good (clears rollback;
  also raises the anti-rollback floor to its version)

Faults (injected and detected share the name space; `src` distinguishes):
- `[STAGE] FAULT_INJECTED name=<freeze|nack|garbage|cut|stall> src=<renode|host>`
- `[STAGE] FAULT_DETECTED name=<freeze|nack|bus_timeout|stall> detail=<...>`
- `[STAGE] FAULT_RECOVERED name=<...> action=<bus_recovery|rollback|resync>`

OTA:
- `[STAGE] OTA_BEGIN slot=<A|B> size=<n>`
- `[STAGE] OTA_VERIFY_OK crc=<hex>` / `[STAGE] OTA_VERIFY_FAIL reason=<crc|size|header|signature|downgrade>`
  — `signature` and `downgrade` added in B3 (contract v0.7)
- `[STAGE] OTA_PENDING_SET slot=<A|B>` — next boot will try the new image

## Progress markers — `[PROGRESS] <CHECKPOINT> bytes_done=<n> bytes_total=<m>`

Emitted during flash programming (log flush and OTA) at every sector boundary
and at the OTA quartiles. Checkpoint names (identical to the in-firmware
`checkpoint("NAME")` hook symbols P3 aligns reset injection to):
`WP_LOG_PRE_COMMIT`, `WP_LOG_POST_COMMIT`, `WP_OTA_PRE_ERASE`,
`WP_OTA_PROGRAM_25`, `WP_OTA_PROGRAM_50`, `WP_OTA_PROGRAM_75`,
`WP_OTA_POST_PROGRAM`, `WP_OTA_PRE_CONFIRM`, `WP_OTA_POST_CONFIRM`,
and (B3, contract v0.7) `WP_OTA_PRE_VERIFY`, `WP_OTA_PRE_COPY`,
`WP_OTA_POST_COPY` — verification and the staging→slot copy sit
between POST_PROGRAM and PRE_CONFIRM.

## OTA wire protocol (live since M4)

Text lines on the same UART, host → device unless noted:

- `OTA_BEGIN <body_len> <body_crc32 hex8> <version packed dec>` —
  version is (major<<16)|(minor<<8)|patch. Device answers with the
  `[STAGE] OTA_BEGIN` marker (target = the non-active slot).
- `D<hex>` — body bytes, up to 256 per line, lowercase or uppercase
  hex. Device answers `OTA_ACK <offset>` (device → host) after every
  1024 body bytes and at the final byte.
- `OTA_END` — since B3 the body lands in the SPI NOR staging area,
  not the slot: the device verifies the staged body's CRC32 and its
  Ed25519 signature, copies it into the slot, writes the image
  header, and sets the slot pending; answers with the OTA_VERIFY /
  OTA_PENDING_SET stage markers and `OTA_DONE` (device → host).
  The signature travels inside the body (its first 64 bytes) — the
  wire format itself is unchanged from M4.
- `OTA_ERROR <what> rc=<n>` (device → host) — the session is aborted;
  a new OTA_BEGIN is required. Nothing in internal flash was touched
  before verification passed, so the running firmware is unaffected.
- Any other line is ignored (the UART is shared with telemetry).

## Test sentinels (test builds only)
- `[TEST] PASS name=<suite>` / `[TEST] FAIL name=<suite> reason=<...>`
- A Renode Robot suite may treat `[TEST] FAIL` as an immediate failure and
  must not require `[TEST] PASS` from production builds (they never emit it).

## Rules
- Normal telemetry/data lines never start with `[STAGE]`, `[PROGRESS]`, or
  `[TEST]` — the prefixes are reserved so parsers can split streams reliably.
- Markers are emitted in virtual time order; no marker is ever emitted
  retroactively after a reset (state is re-derived and re-announced via the
  BOOT_* sequence instead).
