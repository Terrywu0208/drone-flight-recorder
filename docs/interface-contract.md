# Interface contract with P3 (HIL/CI test farm)

Version 0.1 — 2026-12-28, in response to P3's interface requirements list.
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
- Trial phase (M0–M2, before the bootloader exists): `build/app.elf` /
  `build/app.bin` only; the slot artefacts appear with M4 and `app.elf` is retired.
- `build/results.json` — `{renode_version, images: {name: {path, sha256, size}},
  tests: {host: pass/fail counts, renode: pass/fail counts}, stages_seen: [...]}`
- `build/flash_image.bin` — full 1 MB flash image (bootloader + config + active
  slot + log region) exported after OTA/log test runs, for offline inspection
  by `tools/log_dump` and by P3.

## 3. Renode loading — the verb is `load`, never `reset` (CONFIRMED, adopted)
P3's finding is accepted as a hard rule: a macro named `reset` that silently
reloads firmware makes flash appear to vanish and OTA tests go false-green.
- `sim/scripts/load.resc` — the ONLY full-initialisation entry: creates the
  machine, loads the platform, loads ELF(s), and loads `build/flash_image.bin`
  into the flash region when one is supplied. Helper in
  `sim/scripts/renode_helpers.py` is named `load_firmware()`.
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

## 5. Flash layout (CONFIRMED, documented)
`docs/flash-layout.md` — concrete STM32F407 sector addresses for bootloader,
config A/B, slot A, slot B, reserved sector, and the log region, plus the
config-page format and image-header format. Summary: bootloader 32 KB @
0x08000000; config A/B 16 KB each; slots 256 KB each @ 0x08020000 /
0x08060000; log region 384 KB @ 0x080A0000.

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

## 7. BME280 platform info (research conclusion; live conclusion after M0-S1)
- Platform: `platforms/boards/stm32f4_discovery-kit.repl` on
  `platforms/cpus/stm32f4.repl` (STM32F407).
- Sensor: Renode built-in model, registration
  `bme280: I2C.BME280 @ i2c1 0x76` — bus is PROVISIONAL: M0 spike S1 tests
  i2c1/i2c2/i2c3 × Renode version (1.17 i2c1 regression, upstream issue #1132)
  and the winner is pinned in `sim/renode.version` + this contract v0.2.
- Feeding values: Monitor/Python property sets only —
  `sysbus.i2c1.bme280 Temperature 25.0` style (exact path per final .repl);
  setters re-encode the data registers immediately. **No RESD support** in
  the BME280 model; time series = scripted property changes over virtual time.
  Freeze injection = stop changing the properties.
- P3 and P1 verify the same thing on M0: both sides take the live run, not
  this document, as ground truth. Spike results are reported to the central
  chat the day S1 closes.
