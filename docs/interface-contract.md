# Interface contract with P3 (HIL/CI test farm)

Version 0.7 — 2027-01-01. v0.6 — 2026-12-30. v0.1 2026-12-28, in response to P3's interface
requirements list. v0.2 changes sections 5 and 7 only: target platform moved
STM32F407 → STM32F746 after spike S1 (flash addresses changed accordingly;
BME280 platform info is now a live conclusion, not provisional).
v0.4 (2026-12-30): two changes. (1) **Image layout**: the application
vector table moved from slot+32 to slot+128 (Cortex-M VTOR alignment;
found by the FreeRTOS handler-installation assert). The 32-byte header is
unchanged; 96 zero pad bytes follow it and are part of the CRC-covered
body, so image_length grew by 96 and body offsets shifted by +96 — a
corruption fixture that flips a body byte should aim past offset
slot+128 (this repo's `tools/corrupt_image.py` now flips slot+128+0x40).
(2) `[STAGE] RTOS_START` is now emitted (M2 delivered).
v0.3 (2026-12-29): sections 1, 2, 3 and 6 are now **implemented**, ahead of
their original milestones, at P3's request — see the implementation status
box at the end of this document for what exactly is live, what is skeleton,
v0.4 clarification (2026-12-30, no behaviour change): the sensor-stale
detector works on raw ADC values — 250 consecutive identical raw reads
(5.0 s at 50 Hz) latch `sensor_stale`, by design. A real BME280's raw
output always dithers in the low bits, so a live sensor never trips it;
the Renode model's property-fed values are perfectly static, so **a
static property feed in simulation WILL trip the fault after ~5 s, and
that is a true positive, not a false alarm**. Scenarios that want a
healthy run must vary the properties (any of Temperature / Pressure /
Humidity) at least once per 5 s window; scenarios that stop varying
them are, by definition, staging the freeze fault. The detector will
not be relaxed under a simulation flag — firmware behaviour is
identical in both venues.
v0.5 (2026-12-30): two notes. (1) LOG_READY is now emitted (M3), as
`[STAGE] LOG_READY gen=<g> recovered=<n> erase_count=<e>` (this is the exact field set; it supersedes the provisional format sketched in uart-protocol.md before M3), plus the
first write-progress markers WP_LOG_PRE_COMMIT / WP_LOG_POST_COMMIT.
(2) **Reset mechanics corrected**: this Renode build registers no
reset macro by itself, so a bare `machine Reset` zeroes PC/SP and
halts the CPU. `sim/scripts/load.resc` now defines `macro reset`
(re-loads the bootloader ELF, re-vectoring the CPU; flash contents
survive). With it, `machine Reset` behaves as section 3 describes —
verified end-to-end (second boot recovered all pre-reset log
records). Anyone scripting resets against this repo needs the
updated load.resc.
v0.6 (2026-12-30): M4 landed — the bootloader writes flash, and OTA
is live. (1) **Bootloader write side**: pending images consume a
persisted boot_count per boot; 3 unconfirmed boots →
`BOOT_ROLLBACK reason=unconfirmed` (persisted); a confirmed pending
image is promoted by the application itself (`IMAGE_CONFIRMED`,
after its sensor/log self-check); a corrupt pending image is
cleared persistently after the fallback. Config updates are
ping-pong CRC-committed writes (boot_config). (2) **OTA**: the wire
protocol in docs/uart-protocol.md (OTA_BEGIN / D<hex> / OTA_END,
OTA_ACK every 1024 bytes) is implemented by ota_agent in the app;
all WP_OTA_* checkpoints are emitted, with
`bytes_done=<n> bytes_total=<m>` fields — the WP_LOG_* markers now
carry the same two fields (format aligned to section 6).
OTA_VERIFY_OK / OTA_VERIFY_FAIL / OTA_PENDING_SET are emitted.
(3) **RTOS_START now reads tasks=5** (the OTA agent is the fifth
task). (4) **Transport caveat for scenario authors**: on this
Renode build's UART model, `Write Line To Uart` delivers a whole
line faster than the guest's receive path takes it and bytes are
lost; write char-by-char (`Write Char On Uart`, or
`waitForEcho=false` plus char pacing) for any input scenario —
this repo's tests/renode/ota.robot + ota_lib.py show the working
pattern. This is a harness property, not firmware behaviour.
and the two known differences from the v0.1 text (trial-phase artefact
names, and the `load_firmware()` helper realised as an include file).
v0.7 (2027-01-01): B3 expansion — SPI NOR staging + signed OTA.
(1) **Flash layout v2**: the bootloader region is now sectors 0–1
(64 KB, 0x08000000–0x0800FFFF); the config pages moved to sector 2
(A, 0x08010000) and sector 3 (B, 0x08018000). Slots and the log
region are unchanged. Anything that pokes config pages by address
must use the new addresses (firmware/include/flash_layout.h is the
source of truth, as always). (2) **Signed images**: the image body
now starts with a 64-byte Ed25519 signature (body[64..] is the
authenticated region; layout in flash_layout.h). pack_image.py signs
every image with the project's public TEST key (tools/test_keys/ —
a deliberate public fixture, see its warning). The bootloader
verifies CRC + signature + the anti-rollback floor before jumping;
`BOOT_ROLLBACK` gains reasons `bad_signature` and `downgrade`;
`BOOT_CONFIG` gains a `min_version=<packed>` field. Corruption
fixtures that flip body bytes still land past slot+128 as before —
they now fail CRC first, so expected reasons for bit-flip fixtures
are unchanged. (3) **OTA is staged**: transfers land in the SPI NOR
staging area and are copied to the target slot only after CRC and
signature verification pass; the wire protocol is unchanged
(OTA_BEGIN / D<hex> / OTA_END — the signature travels inside the
body). New progress markers WP_OTA_PRE_VERIFY, WP_OTA_PRE_COPY,
WP_OTA_POST_COPY; `OTA_VERIFY_FAIL` gains reasons `signature` and
`downgrade`. The app emits `[STAGE] STAGE_READY jedec=<6 hex>
capacity=<n>` (or STAGE_FAIL) after LOG_READY. (4) **Platform**:
sim/platforms/f7_bme280.repl now also carries the SPI flash
(Micron_MT25Q on SPI1, 1 MiB) with PA4 wired to its chip-select
input (`gpioPortA: 4 -> spiFlash@0` — the wiring is load-bearing,
see docs/spikes.md S4); reinstall with `make sim-install`.
P3 consumes this project only through this contract. Any change to a
"confirmed" item is announced to P3 via the central chat before it lands.

## 1. Build — single entry point (CONFIRMED)
- `make ci` — host unit tests → cross-build all images → Renode Robot suites.
  Emits JUnit XML + `results.json` (schema in section 2).
- `make test-host` — host unit tests only (fast, no Renode). *(Added 2026-12-28:
  previously host tests were only reachable through `make ci`.)*
- `make faults` — full fault-injection suite standalone (host fault model +
  Renode suites), M5.
- All three targets fail loudly until their milestone lands; never fake success.

## 2. Build artefacts — fixed paths and names (CONFIRMED, new)
All under `build/`, produced by every `make ci`:
- `build/bootloader.elf` / `build/bootloader.bin`
- `build/app_a.elf` / `build/app_a.bin` — application linked for slot A
- `build/app_b.elf` / `build/app_b.bin` — application linked for slot B
- Trial phase note (superseded in v0.3): the slot artefacts and bootloader
  were pulled forward from M4 — all artefact names above are produced today;
  no `build/app.elf` phase exists.
- `build/results.json` — `{renode_version, images: {name: {path, sha256, size}},
  tests: {host: pass/fail counts, renode: pass/fail counts}, stages_seen: [...]}`
- `build/flash_image.bin` — full 1 MB flash image (bootloader + config + active
  slot + log region) exported after OTA/log test runs, for offline inspection
  by `tools/log_dump` and by P3.

## 3. Renode loading — the verb is `load`, never `reset` (CONFIRMED, adopted)
P3's finding is accepted as a hard rule: a macro named `reset` that silently
reloads firmware makes flash appear to vanish and OTA tests go false-green.
- `sim/scripts/load.resc` — the ONLY full-initialisation entry: creates the
  machine, loads the platform, loads the bootloader ELF, and loads
  `build/flash_image.bin` into the flash region. (v0.3 implementation note:
  realised as a plain include file run from the repo root — the
  `load_firmware()` Python helper from the v0.1 text was dropped in favour
  of the simpler include; the semantics are identical.)
- `soft_reset` — CPU/machine reset ONLY (`machine Reset` semantics within the
  same Renode process). It never reloads an ELF and never touches flash
  contents. All OTA power-cut points use `soft_reset`.
- No script, macro, function, or Make target in this repo may be named
  `reset` if it reloads firmware. A bare `reset` name is reserved for
  `soft_reset` semantics.
- Persistence boundary (honest): within one Renode process, flash state
  survives `soft_reset`; across a process restart it does NOT (stock Renode
  has no file-backed flash). OTA suites therefore run load → all cut points →
  assertions inside a single Renode process, and export `flash_image.bin`
  at checkpoints where cross-process inspection is needed.

## 4. UART sentinel / stage markers (P1 list defined — see docs/uart-protocol.md)
Plain-text lines, one per event, regex-friendly for Robot `Wait For Line On Uart`
and for P3's log parser. Format: `[STAGE] <NAME> [key=value ...]`.
P1's stage list, progress markers (section 6) and test sentinels
(`[TEST] PASS` / `[TEST] FAIL reason=...`) are defined in
`docs/uart-protocol.md`, which is the shared-contract document: P3 codes
against it, P1 does not change marker names without telling P3 first.

## 5. Flash layout (CONFIRMED, documented; updated 2026-12-29 for STM32F746; v2 in v0.7)
`docs/flash-layout.md` — concrete STM32F746 sector addresses for bootloader,
config A/B, slot A, slot B, reserved sector, and the log region, plus the
config-page format and image-header format. Summary (layout v2, B3):
bootloader 64 KB @ 0x08000000 (sectors 0–1); config A/B 32 KB each
(sectors 2/3 @ 0x08010000 / 0x08018000); slot A sectors
4–5 @ 0x08020000 (384 KB physical), slot B sector 6 @ 0x08080000 (256 KB),
usable image size capped at 256 KB; log region 256 KB @ 0x080C0000
(sector 7). The image body carries a 64-byte Ed25519 signature at its
start (v0.7 item 2).

## 6. Write-progress markers for cut-point alignment (CONFIRMED, new)
Two channels, same names:
- UART: `[PROGRESS] <CHECKPOINT> bytes_done=<n> bytes_total=<m>` lines during
  flash programming (log flush and OTA), at every sector boundary and at
  25/50/75% of an OTA image program.
- In-firmware: a `checkpoint("NAME")` call at the same points (a no-op in
  production builds, a hookable symbol in test builds) so Renode `AddHook`
  can stop at the exact instruction, not just near a UART line.
Checkpoint names: `WP_LOG_PRE_COMMIT`, `WP_LOG_POST_COMMIT`,
`WP_OTA_PRE_ERASE`, `WP_OTA_PROGRAM_25`, `WP_OTA_PROGRAM_50`,
`WP_OTA_PROGRAM_75`, `WP_OTA_POST_PROGRAM`, `WP_OTA_PRE_CONFIRM`,
`WP_OTA_POST_CONFIRM`. P3 aligns its reset injection to these names.

## 7. BME280 platform info (LIVE conclusion, spike S1 closed 2026-12-29)
- Platform: **STM32F746** — `platforms/cpus/stm32f746.repl` with the
  project overlay in `sim/platforms/` (stock cpu .repl minus the cosmetic
  ApplySVD download line), Renode **1.16.1** pinned in `sim/renode.version`.
  The STM32F407/F4-Discovery platform is **disqualified**: 1.16.1's
  STM32F4_I2C never calls `FinishTransmission()`, poisoning the BME280
  model after the first transaction (source-verified, four firmware
  sequences tested — see `docs/spikes.md`).
- Sensor: Renode built-in model, registration
  `bme280: I2C.BME280 @ i2c1 0x76` on **i2c1** (confirmed live: 1000x
  chip-ID + burst-read iterations, 0 failures, via `STM32F7_I2C`).
- Feeding values: Monitor/Python property sets only —
  `sysbus.i2c1.bme280 Temperature 25.0` style (exact path per final .repl);
  setters re-encode the data registers immediately. **No RESD support** in
  the BME280 model; time series = scripted property changes over virtual time.
  Freeze injection = stop changing the properties.
- P3 and P1 verify the same thing on M0: both sides take the live run, not
  this document, as ground truth. Spike results are reported to the central
  chat the day S1 closes.

## Implementation status (v0.3, 2026-12-29 — verified by `make ci`)

- Section 1/2 (build + artefacts): **live.** `make ci` runs host tests,
  cross-builds bootloader + both slot images, assembles `flash_image.bin`,
  runs the Renode smoke suite, and emits `build/results.json` (per-artefact
  sha256/size, host-test counts, smoke result, pinned Renode version).
  `app_a.bin` / `app_b.bin` are headered images (32-byte header + body,
  ready to flash at the slot base); the ELF files carry the same code for
  debugging. `build/app_a.body.bin` / `app_b.body.bin` are intermediate
  headerless bodies (not contract artefacts).
- Section 3 (loading): **live.** `sim/scripts/load.resc` verified end-to-end
  (full marker sequence observed). `make sim-install` copies the
  `sim/platforms/` overlays into the Renode tree.
- Section 4 (UART markers): **partially live, by design.** The skeleton
  firmware emits, in order: BOOT_START, BOOT_CONFIG, BOOT_JUMP (or
  BOOT_ROLLBACK / BOOT_RECOVERY_UART), APP_START, SENSOR_PROBE_OK/FAIL,
  SAMPLE_LOOP_START — asserted by `tests/renode/smoke.robot`. RTOS_START
  is emitted since M2 (v0.4, tasks=5 since M4); LOG_READY since M3 (v0.5);
  IMAGE_CONFIRMED and the OTA_* markers since M4 (v0.6). Not yet emitted:
  the FAULT_* markers (M5). Since M4 the bootloader writes the config
  pages (boot_count increments, rollback and promotion persistence);
  it still never writes image slots.
- Section 5 (flash layout): **live** as documented; the machine-readable
  source of truth is `firmware/include/flash_layout.h` (section 8 of
  P3's list: CRC32 at image-header offset +12 and config-page offset +16,
  config `generation` at +4 doubles as the config write counter, log-sector
  `erase_count` at log-sector offset +4; no cryptographic signature).
- Section 6 (write-progress markers): **live.** WP_LOG_* (M3) and
  WP_OTA_* (M4) are all emitted, each with bytes_done/bytes_total.
- Corrupt-image fallback (2026-12-29, P3 farm finding, P1 ruling): a
  corrupt **active** image now falls back to the other slot
  (BOOT_ROLLBACK reason=bad_crc/bad_header) instead of going straight to
  BOOT_RECOVERY_UART; recovery is reserved for "no valid image anywhere".
  Covered by `tests/renode/rollback.robot` in `make ci`.
- Host tests (section 1): **live** — `make test-host`, Unity, 34 tests
  over ring_buffer / crc / record / bme280 / health / jitter / flash_log /
  boot_config / ota_core (including the 50-case OTA power-cut matrix),
  JUnit XML at `build/test-results.xml`.
